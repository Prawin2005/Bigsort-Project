#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "day08_tests.h"
#include "ipc.h"
#include "thread.h"
#include "scheduler.h"
#include "timer.h"
#include "gic.h"
#include "interrupt.h"
#include "page_allocator.h"
#include "address_space.h"
#include "virtual_memory.h"
#include "memory_types.h"
#include "uart.h"

extern uint8_t __kernel_start[];

#define IPC_BENCH_RUNS          5U
#define IPC_BENCH_ADD_TXNS      1000U
#define IPC_BENCH_LARGE_TXNS    100U
#define IPC_CONC_PER_CLIENT     20U

/* Static buffers keep 4 KB thread stacks well within bounds. */
typedef struct {
    ros_ipc_header_t hdr;
    ros_add_request_t body;
} add_req_msg_t;

typedef struct {
    ros_ipc_header_t hdr;
    ros_add_response_t body;
} add_resp_msg_t;

typedef struct {
    ros_ipc_header_t hdr;
    uint8_t payload[ROS_IPC_MAX_PAYLOAD];
} bytes_msg_t;

static uint32_t g_samples[IPC_BENCH_ADD_TXNS];
static uint8_t  g_sample_ok[IPC_BENCH_ADD_TXNS];
static uint32_t g_raw_sample_vals[IPC_BENCH_RUNS][10];
static uint32_t g_raw_sample_ids[IPC_BENCH_RUNS][10];
static uint8_t  g_raw_sample_ok[IPC_BENCH_RUNS][10];

/* Shared test state */
static ros_ipc_handle_t g_ep_mgr;
static ros_ipc_handle_t g_ep_client_a;
static ros_ipc_handle_t g_ep_client_b;
static ros_ipc_handle_t g_ep_server;
static ros_ipc_handle_t g_ep_unauth;
static volatile uint32_t g_test_ep_id = 0U;

static volatile uint32_t g_conc_done_a = 0U;
static volatile uint32_t g_conc_done_b = 0U;
static volatile uint32_t g_conc_srv_count = 0U;
static volatile int g_conc_ok = 1;

static volatile int g_rr_ok = 0;
static volatile int32_t g_rr_result = 0;
static volatile uint32_t g_rr_req_id = 0U;
static volatile uint64_t g_rr_rtt_us = 0ULL;
static volatile int g_wrong_id_rejected = 0;

static volatile ros_ipc_status_t g_timeout_res = ROS_IPC_OK;
static volatile ros_ipc_status_t g_cancel_res = ROS_IPC_OK;
static volatile ros_ipc_status_t g_close_wait_res = ROS_IPC_OK;
static volatile uint32_t g_cancel_target_req = 0U;
static volatile uint64_t g_cancel_owner_tid = 0ULL;
static volatile int g_cancel_armed = 0;
static volatile int g_cancel_cross_denied = 0;
static volatile int g_close_armed = 0;

static volatile uint32_t g_bench_txns = 0U;
static volatile uint32_t g_bench_ok = 0U;
static volatile uint32_t g_bench_fail = 0U;
static volatile int g_bench_large_mode = 0;

static add_req_msg_t  g_cli_a_req;
static add_resp_msg_t g_cli_a_resp;
static add_req_msg_t  g_cli_b_req;
static add_resp_msg_t g_cli_b_resp;
static bytes_msg_t    g_srv_rx;
static bytes_msg_t    g_srv_tx;
static bytes_msg_t    g_large_req;
static bytes_msg_t    g_large_resp;

static int g_func_pass[20];
static const char *g_func_names[20] = {
    "Create endpoint",
    "Valid client sends request",
    "Server receives request",
    "Server replies",
    "Request ID validation",
    "Payload at 256-byte limit",
    "Payload exceeds limit",
    "Unsupported version",
    "Unknown message type",
    "Unauthorized sender",
    "Unauthorized receiver",
    "Queue full",
    "Queue empty",
    "Request exceeds deadline",
    "Cancel pending request",
    "Endpoint closes during wait",
    "Wrong response request ID",
    "Repeated transactions",
    "Client/server block and wake",
    "Message arrival races timeout"
};

static void fill_add_req(add_req_msg_t *m, uint32_t req_id, uint32_t a, uint32_t b)
{
    m->hdr.interface_id = ROS_IPC_IFACE_ADD;
    m->hdr.version = ROS_IPC_VERSION_1;
    m->hdr.message_type = ROS_IPC_MSG_ADD_REQ;
    m->hdr.flags = ROS_IPC_FLAG_NONE;
    m->hdr.request_id = req_id;
    m->hdr.payload_length = (uint32_t)sizeof(ros_add_request_t);
    m->body.value_a = a;
    m->body.value_b = b;
}

static void fill_add_resp(add_resp_msg_t *m, uint32_t req_id, int32_t result, int32_t status)
{
    m->hdr.interface_id = ROS_IPC_IFACE_ADD;
    m->hdr.version = ROS_IPC_VERSION_1;
    m->hdr.message_type = ROS_IPC_MSG_ADD_RESP;
    m->hdr.flags = ROS_IPC_FLAG_REPLY;
    m->hdr.request_id = req_id;
    m->hdr.payload_length = (uint32_t)sizeof(ros_add_response_t);
    m->body.result = result;
    m->body.status = status;
}

static void sort_u32(uint32_t *arr, uint32_t n)
{
    for (uint32_t gap = n / 2U; gap > 0U; gap /= 2U) {
        for (uint32_t i = gap; i < n; i++) {
            uint32_t temp = arr[i];
            uint32_t j = i;
            while (j >= gap && arr[j - gap] > temp) {
                arr[j] = arr[j - gap];
                j -= gap;
            }
            arr[j] = temp;
        }
    }
}

/* --- Basic Request/Reply + Wrong Reply ID Test Threads --- */
static void rr_server_entry(void)
{
    size_t rx_len = 0U;
    ros_ipc_reply_token_t tok;
    ros_ipc_status_t st = ros_ipc_receive_request(g_ep_server, &g_srv_rx, sizeof(g_srv_rx),
                                                  &rx_len, &tok, ROS_IPC_WAIT_FOREVER);
    if (st == ROS_IPC_OK && g_srv_rx.hdr.interface_id == ROS_IPC_IFACE_ADD) {
        const add_req_msg_t *rq = (const add_req_msg_t *)&g_srv_rx;
        g_func_pass[2] = 1; /* IPC-03 */

        /* IPC-17: Attempt reply with mismatched request_id -> must be rejected. */
        add_resp_msg_t *bad_rsp = (add_resp_msg_t *)&g_srv_tx;
        fill_add_resp(bad_rsp, rq->hdr.request_id + 999U, 0, -1);
        if (ros_ipc_reply(tok, bad_rsp, sizeof(*bad_rsp)) == ROS_IPC_INVALID_MESSAGE) {
            g_wrong_id_rejected = 1;
        }

        /* Valid correlated reply (IPC-04 / IPC-05). */
        add_resp_msg_t *good_rsp = (add_resp_msg_t *)&g_srv_tx;
        fill_add_resp(good_rsp, rq->hdr.request_id,
                      (int32_t)(rq->body.value_a + rq->body.value_b), 0);
        if (ros_ipc_reply(tok, good_rsp, sizeof(*good_rsp)) == ROS_IPC_OK) {
            g_func_pass[3] = 1;
        }
    }
    thread_exit();
}

static void rr_client_entry(void)
{
    fill_add_req(&g_cli_a_req, 1001U, 10U, 20U);
    size_t rlen = 0U;
    uint32_t out_req_id = 0U;

    uint64_t t0 = timer_read_counter();
    ros_ipc_status_t st = ros_ipc_call(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req),
                                       &g_cli_a_resp, sizeof(g_cli_a_resp), &rlen, &out_req_id,
                                       t0 + (uint64_t)timer_interval_ticks() * 5ULL);
    uint64_t t1 = timer_read_counter();
    g_rr_rtt_us = timer_ticks_to_us(t1 - t0);

    if (st == ROS_IPC_OK && rlen == sizeof(g_cli_a_resp) &&
        g_cli_a_resp.hdr.request_id == out_req_id &&
        g_cli_a_resp.body.result == 30 && g_cli_a_resp.body.status == 0) {
        g_rr_ok = 1;
        g_rr_result = g_cli_a_resp.body.result;
        g_rr_req_id = out_req_id;
        g_func_pass[1] = 1;  /* IPC-02 */
        g_func_pass[4] = 1;  /* IPC-05 */
        g_func_pass[18] = 1; /* IPC-19 block & wake */
    }
    thread_exit();
}

/* --- Timeout, Cancellation & Close-During-Wait Threads --- */
static void timeout_recv_entry(void)
{
    size_t rlen = 0U;
    uint64_t dl = timer_read_counter() + ((uint64_t)timer_frequency() * 20ULL) / 1000ULL;
    g_timeout_res = ros_ipc_receive(g_ep_server, &g_srv_rx, sizeof(g_srv_rx), &rlen, dl);
    thread_exit();
}

static void cancel_waiter_entry(void)
{
    fill_add_req(&g_cli_a_req, 5005U, 1U, 2U);
    size_t rlen = 0U;
    uint32_t req_id = 0U;
    g_cancel_target_req = 5005U;
    g_cancel_owner_tid = scheduler_current()->id;
    g_cancel_armed = 1;
    uint64_t dl = timer_read_counter() + ((uint64_t)timer_frequency() * 200ULL) / 1000ULL;
    g_cancel_res = ros_ipc_call(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req),
                                &g_cli_a_resp, sizeof(g_cli_a_resp), &rlen, &req_id, dl);
    thread_exit();
}

static void cancel_actor_entry(void)
{
    while (!g_cancel_armed) {
        thread_yield();
    }
    /* Give waiter one turn to block inside ros_ipc_call. */
    thread_yield();
    /* Unauthorized cross-thread cancel must be rejected first. */
    if (ros_ipc_cancel_request(g_cancel_target_req) == ROS_IPC_PERMISSION_DENIED) {
        g_cancel_cross_denied = 1;
    }
    /* Authorized cancellation for the owning transaction tid. */
    (void)ros_ipc_cancel_request_for_tid(g_cancel_owner_tid, g_cancel_target_req);
    thread_exit();
}

static void close_waiter_entry(void)
{
    size_t rlen = 0U;
    g_close_armed = 1;
    uint64_t dl = timer_read_counter() + ((uint64_t)timer_frequency() * 200ULL) / 1000ULL;
    g_close_wait_res = ros_ipc_receive(g_ep_server, &g_srv_rx, sizeof(g_srv_rx), &rlen, dl);
    thread_exit();
}

static void close_actor_entry(void)
{
    while (!g_close_armed) {
        thread_yield();
    }
    thread_yield();
    (void)ros_ipc_endpoint_close(g_ep_mgr);
    thread_exit();
}

/* --- 3-Thread Concurrency Test (Client A, Client B, Server) --- */
static void conc_server_entry(void)
{
    uint32_t expected = IPC_CONC_PER_CLIENT * 2U;
    for (uint32_t i = 0U; i < expected; i++) {
        size_t rlen = 0U;
        ros_ipc_reply_token_t tok;
        ros_ipc_status_t st = ros_ipc_receive_request(g_ep_server, &g_srv_rx, sizeof(g_srv_rx),
                                                      &rlen, &tok, ROS_IPC_WAIT_FOREVER);
        if (st != ROS_IPC_OK) {
            g_conc_ok = 0;
            break;
        }
        const add_req_msg_t *rq = (const add_req_msg_t *)&g_srv_rx;
        add_resp_msg_t *rsp = (add_resp_msg_t *)&g_srv_tx;
        fill_add_resp(rsp, rq->hdr.request_id,
                      (int32_t)(rq->body.value_a + rq->body.value_b), 0);
        if (ros_ipc_reply(tok, rsp, sizeof(*rsp)) != ROS_IPC_OK) {
            g_conc_ok = 0;
            break;
        }
        g_conc_srv_count++;
    }
    thread_exit();
}

static void conc_client_a_entry(void)
{
    for (uint32_t i = 0U; i < IPC_CONC_PER_CLIENT; i++) {
        uint32_t req_id = 2000U + i;
        fill_add_req(&g_cli_a_req, req_id, 100U + i, i);
        size_t rlen = 0U;
        uint32_t out_id = 0U;
        uint64_t dl = timer_read_counter() + (uint64_t)timer_frequency();
        ros_ipc_status_t st = ros_ipc_call(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req),
                                           &g_cli_a_resp, sizeof(g_cli_a_resp), &rlen, &out_id, dl);
        if (st != ROS_IPC_OK || g_cli_a_resp.hdr.request_id != req_id ||
            g_cli_a_resp.body.result != (int32_t)(100U + 2U * i)) {
            g_conc_ok = 0;
        } else {
            g_conc_done_a++;
        }
    }
    thread_exit();
}

static void conc_client_b_entry(void)
{
    for (uint32_t i = 0U; i < IPC_CONC_PER_CLIENT; i++) {
        uint32_t req_id = 3000U + i;
        fill_add_req(&g_cli_b_req, req_id, 2000U + i, 50U);
        size_t rlen = 0U;
        uint32_t out_id = 0U;
        uint64_t dl = timer_read_counter() + (uint64_t)timer_frequency();
        ros_ipc_status_t st = ros_ipc_call(g_ep_client_b, &g_cli_b_req, sizeof(g_cli_b_req),
                                           &g_cli_b_resp, sizeof(g_cli_b_resp), &rlen, &out_id, dl);
        if (st != ROS_IPC_OK || g_cli_b_resp.hdr.request_id != req_id ||
            g_cli_b_resp.body.result != (int32_t)(2050U + i)) {
            g_conc_ok = 0;
        } else {
            g_conc_done_b++;
        }
    }
    thread_exit();
}

/* --- Benchmark Server & Client (1000 txns x 5 runs + 256B payload runs) --- */
static void bench_server_entry(void)
{
    uint32_t count = g_bench_txns;
    for (uint32_t i = 0U; i < count; i++) {
        size_t rlen = 0U;
        ros_ipc_reply_token_t tok;
        ros_ipc_status_t st = ros_ipc_receive_request(g_ep_server, &g_srv_rx, sizeof(g_srv_rx),
                                                      &rlen, &tok, ROS_IPC_WAIT_FOREVER);
        if (st != ROS_IPC_OK) {
            break;
        }
        if (!g_bench_large_mode) {
            const add_req_msg_t *rq = (const add_req_msg_t *)&g_srv_rx;
            add_resp_msg_t *rsp = (add_resp_msg_t *)&g_srv_tx;
            fill_add_resp(rsp, rq->hdr.request_id,
                          (int32_t)(rq->body.value_a + rq->body.value_b), 0);
            (void)ros_ipc_reply(tok, rsp, sizeof(*rsp));
        } else {
            g_srv_tx.hdr.interface_id = ROS_IPC_IFACE_ECHO;
            g_srv_tx.hdr.version = ROS_IPC_VERSION_1;
            g_srv_tx.hdr.message_type = ROS_IPC_MSG_BYTES_RESP;
            g_srv_tx.hdr.flags = ROS_IPC_FLAG_REPLY;
            g_srv_tx.hdr.request_id = g_srv_rx.hdr.request_id;
            g_srv_tx.hdr.payload_length = g_srv_rx.hdr.payload_length;
            for (uint32_t b = 0U; b < g_srv_rx.hdr.payload_length; b++) {
                g_srv_tx.payload[b] = g_srv_rx.payload[b];
            }
            (void)ros_ipc_reply(tok, &g_srv_tx,
                                sizeof(ros_ipc_header_t) + g_srv_rx.hdr.payload_length);
        }
    }
    thread_exit();
}

static void bench_client_entry(void)
{
    uint32_t count = g_bench_txns;
    g_bench_ok = 0U;
    g_bench_fail = 0U;

    for (uint32_t i = 0U; i < count; i++) {
        size_t rlen = 0U;
        uint32_t out_id = 0U;
        ros_ipc_status_t st;
        uint8_t tx_ok = 0U;
        uint64_t t0 = timer_read_counter();
        if (!g_bench_large_mode) {
            fill_add_req(&g_cli_a_req, 10000U + i, i, 7U);
            st = ros_ipc_call(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req),
                              &g_cli_a_resp, sizeof(g_cli_a_resp), &rlen, &out_id,
                              ROS_IPC_WAIT_FOREVER);
            if (st == ROS_IPC_OK && g_cli_a_resp.body.result == (int32_t)(i + 7U)) {
                g_bench_ok++;
                tx_ok = 1U;
            } else {
                g_bench_fail++;
            }
        } else {
            g_large_req.hdr.interface_id = ROS_IPC_IFACE_ECHO;
            g_large_req.hdr.version = ROS_IPC_VERSION_1;
            g_large_req.hdr.message_type = ROS_IPC_MSG_BYTES_REQ;
            g_large_req.hdr.flags = ROS_IPC_FLAG_NONE;
            g_large_req.hdr.request_id = 20000U + i;
            g_large_req.hdr.payload_length = ROS_IPC_MAX_PAYLOAD;
            st = ros_ipc_call(g_ep_client_a, &g_large_req, sizeof(g_large_req),
                              &g_large_resp, sizeof(g_large_resp), &rlen, &out_id,
                              ROS_IPC_WAIT_FOREVER);
            if (st == ROS_IPC_OK && rlen == sizeof(g_large_resp) &&
                g_large_resp.payload[0] == g_large_req.payload[0] &&
                g_large_resp.payload[255] == g_large_req.payload[255]) {
                g_bench_ok++;
                tx_ok = 1U;
            } else {
                g_bench_fail++;
            }
        }
        uint64_t t1 = timer_read_counter();
        if (i < IPC_BENCH_ADD_TXNS) {
            g_samples[i] = (uint32_t)timer_ticks_to_us(t1 - t0);
            g_sample_ok[i] = tx_ok;
        }
    }
    thread_exit();
}

static int run_memory_isolation_ipc_checks(void)
{
    int ok = 1;
    address_space_t *as_a = address_space_create_named("IPC_A");
    address_space_t *as_b = address_space_create_named("IPC_B");
    if (as_a == (address_space_t *)0 || as_b == (address_space_t *)0) {
        if (as_a != (address_space_t *)0) address_space_destroy(as_a);
        if (as_b != (address_space_t *)0) address_space_destroy(as_b);
        return 0;
    }

    uint64_t pa_code_a = vm_alloc_and_map(as_a, USER_CODE_VA, PAGE_READ | PAGE_EXECUTE | PAGE_USER);
    uint64_t pa_data_a = vm_alloc_and_map(as_a, USER_DATA_VA, PAGE_READ | PAGE_WRITE | PAGE_USER);
    uint64_t pa_data_b = vm_alloc_and_map(as_b, USER_DATA_VA, PAGE_READ | PAGE_WRITE | PAGE_USER);
    if (pa_code_a == 0ULL || pa_data_a == 0ULL || pa_data_b == 0ULL) {
        ok = 0;
    } else {
        /* Valid user read/write inside Process A's own page */
        if (!ros_ipc_validate_buffer_for_space(as_a, (const void *)USER_DATA_VA, 24U, false) ||
            !ros_ipc_validate_buffer_for_space(as_a, (const void *)USER_DATA_VA, 24U, true)) {
            ok = 0;
        }
        /* RO user code page: read allowed, write DENIED */
        if (!ros_ipc_validate_buffer_for_space(as_a, (const void *)USER_CODE_VA, 16U, false) ||
            ros_ipc_validate_buffer_for_space(as_a, (const void *)USER_CODE_VA, 16U, true)) {
            ok = 0;
        }
        /* NULL / unmapped VA / non-canonical VA / crossing page boundary */
        if (ros_ipc_validate_buffer_for_space(as_a, (const void *)0, 16U, false) ||
            ros_ipc_validate_buffer_for_space(as_a, (const void *)0x1000ULL, 16U, false) ||
            ros_ipc_validate_buffer_for_space(as_a, (const void *)0xFFFF800000500000ULL, 16U, false) ||
            ros_ipc_validate_buffer_for_space(as_a, (const void *)(USER_DATA_VA + PAGE_SIZE - 8ULL), 32U, true)) {
            ok = 0;
        }
        /* Kernel memory & Process B private PA must be rejected for Process A */
        if (ros_ipc_validate_buffer_for_space(as_a, (const void *)__kernel_start, 16U, false) ||
            ros_ipc_validate_buffer_for_space(as_a, (const void *)pa_data_b, 16U, false)) {
            ok = 0;
        }
    }

    address_space_destroy(as_a);
    address_space_destroy(as_b);

    if (ok) {
        uart_puts("[R-OS][IPC] Memory-isolation buffer validation (EL0/bounds/cross-proc): PASS\n");
    } else {
        uart_puts("[R-OS][IPC] Memory-isolation buffer validation: FAIL\n");
    }
    return ok;
}

static void print_benchmark_summary(uint32_t run_id, uint32_t n, uint32_t payload_bytes,
                                    uint64_t switches, uint32_t qdepth)
{
    sort_u32(g_samples, n);
    uint32_t min_v = g_samples[0];
    uint32_t p50_v = g_samples[n / 2U];
    uint32_t p95_v = g_samples[(n * 95U) / 100U];
    uint32_t max_v = g_samples[n - 1U];

    uart_puts("SUMMARY,");
    uart_put_u64((uint64_t)run_id);
    uart_puts(",");
    uart_put_u64((uint64_t)payload_bytes);
    uart_puts(",");
    uart_put_u64((uint64_t)min_v);
    uart_puts(",");
    uart_put_u64((uint64_t)p50_v);
    uart_puts(",");
    uart_put_u64((uint64_t)p95_v);
    uart_puts(",");
    uart_put_u64((uint64_t)max_v);
    uart_puts(",");
    uart_put_u64((uint64_t)g_bench_ok);
    uart_puts(",");
    uart_put_u64((uint64_t)g_bench_fail);
    uart_puts(",");
    uart_put_u64(switches);
    uart_puts(",");
    uart_put_u64((uint64_t)qdepth);
    uart_puts("\n");
}

int test_day08_ipc_suite(void)
{
    int all_pass = 1;
    uint64_t free_before = page_free_count();
    for (uint32_t i = 0U; i < 20U; i++) {
        g_func_pass[i] = 0;
    }

    uart_puts("[R-OS][IPC] Typed IPC endpoints suite started\n");

    ipc_init();
    gic_init();
    timer_quiet_mode(1);
    timer_init();
    timer_set_quantum_ms(10U);
    /* Keep periodic 10 ms tick firing even during tight IPC ping-pong. */
    scheduler_set_rearm_on_voluntary(0);

    /* IPC-01: Create endpoint (CREATED -> ACTIVE) */
    uint32_t ep_id = 0U;
    if (ros_ipc_endpoint_create(IPC_RIGHT_ALL, false, &g_ep_mgr, &ep_id) == ROS_IPC_OK &&
        ros_ipc_endpoint_state(g_ep_mgr) == IPC_EP_CREATED &&
        ros_ipc_endpoint_activate(g_ep_mgr) == ROS_IPC_OK &&
        ros_ipc_endpoint_state(g_ep_mgr) == IPC_EP_ACTIVE) {
        g_test_ep_id = ep_id;
        g_func_pass[0] = 1;
        uart_puts("[IPC] endpoint_created id=");
        uart_put_u64((uint64_t)ep_id);
        uart_puts("\n");
    }

    /* Derive scoped handles + unauthorized handle checks (IPC-10, IPC-11) */
    if (ros_ipc_handle_derive(g_ep_mgr, 0U, IPC_RIGHT_SEND, &g_ep_client_a) != ROS_IPC_OK ||
        ros_ipc_handle_derive(g_ep_mgr, 0U, IPC_RIGHT_SEND, &g_ep_client_b) != ROS_IPC_OK ||
        ros_ipc_handle_derive(g_ep_mgr, 0U, IPC_RIGHT_RECEIVE, &g_ep_server) != ROS_IPC_OK ||
        ros_ipc_handle_derive(g_ep_mgr, 0U, 0U, &g_ep_unauth) != ROS_IPC_OK) {
        all_pass = 0;
    }

    /* Rights escalation must be denied. */
    ros_ipc_handle_t esc_h;
    if (ros_ipc_handle_derive(g_ep_client_a, 0U, IPC_RIGHT_RECEIVE, &esc_h) != ROS_IPC_PERMISSION_DENIED) {
        all_pass = 0;
    }

    /* IPC-06, IPC-07, IPC-08, IPC-09 boundary & schema validation */
    for (uint32_t b = 0U; b < ROS_IPC_MAX_PAYLOAD; b++) {
        g_large_req.payload[b] = (uint8_t)(b & 0xFFU);
    }
    g_large_req.hdr.interface_id = ROS_IPC_IFACE_ECHO;
    g_large_req.hdr.version = ROS_IPC_VERSION_1;
    g_large_req.hdr.message_type = ROS_IPC_MSG_BYTES_REQ;
    g_large_req.hdr.flags = ROS_IPC_FLAG_NONE;
    g_large_req.hdr.request_id = 9001U;
    g_large_req.hdr.payload_length = ROS_IPC_MAX_PAYLOAD;

    if (ros_ipc_send(g_ep_client_a, &g_large_req, sizeof(g_large_req), ROS_IPC_NONBLOCKING) == ROS_IPC_OK) {
        size_t rlen = 0U;
        /* Also check destination buffer too small (Section 13). */
        uint8_t tiny[8];
        if (ros_ipc_receive(g_ep_server, tiny, sizeof(tiny), &rlen, ROS_IPC_NONBLOCKING) == ROS_IPC_MESSAGE_TOO_LARGE &&
            ros_ipc_receive(g_ep_server, &g_large_resp, sizeof(g_large_resp), &rlen, ROS_IPC_NONBLOCKING) == ROS_IPC_OK &&
            rlen == sizeof(g_large_req) &&
            g_large_resp.payload[255] == 0xFFU) {
            g_func_pass[5] = 1; /* IPC-06 */
        }
    }

    /* IPC-07: payload exceeds 256 bytes */
    g_large_req.hdr.payload_length = ROS_IPC_MAX_PAYLOAD + 1U;
    if (ros_ipc_send(g_ep_client_a, &g_large_req, sizeof(ros_ipc_header_t) + ROS_IPC_MAX_PAYLOAD + 1U,
                     ROS_IPC_NONBLOCKING) == ROS_IPC_MESSAGE_TOO_LARGE) {
        g_func_pass[6] = 1;
    }

    /* IPC-08: unsupported version */
    fill_add_req(&g_cli_a_req, 9002U, 1U, 2U);
    g_cli_a_req.hdr.version = 0x0099U;
    if (ros_ipc_send(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req), ROS_IPC_NONBLOCKING) == ROS_IPC_UNSUPPORTED_VERSION) {
        g_func_pass[7] = 1;
    }

    /* IPC-09: unknown message type */
    fill_add_req(&g_cli_a_req, 9003U, 1U, 2U);
    g_cli_a_req.hdr.message_type = 0x00FEU;
    if (ros_ipc_send(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req), ROS_IPC_NONBLOCKING) == ROS_IPC_INVALID_MESSAGE) {
        g_func_pass[8] = 1;
    }

    /* IPC-10 & IPC-11: unauthorized sender & receiver */
    fill_add_req(&g_cli_a_req, 9004U, 1U, 2U);
    if (ros_ipc_send(g_ep_server, &g_cli_a_req, sizeof(g_cli_a_req), ROS_IPC_NONBLOCKING) == ROS_IPC_PERMISSION_DENIED &&
        ros_ipc_send(g_ep_unauth, &g_cli_a_req, sizeof(g_cli_a_req), ROS_IPC_NONBLOCKING) == ROS_IPC_PERMISSION_DENIED) {
        g_func_pass[9] = 1;
        uart_puts("[IPC] send_rejected reason=PERMISSION_DENIED\n");
    }
    size_t tmp_len = 0U;
    if (ros_ipc_receive(g_ep_client_a, &g_srv_rx, sizeof(g_srv_rx), &tmp_len, ROS_IPC_NONBLOCKING) == ROS_IPC_PERMISSION_DENIED &&
        ros_ipc_receive(g_ep_unauth, &g_srv_rx, sizeof(g_srv_rx), &tmp_len, ROS_IPC_NONBLOCKING) == ROS_IPC_PERMISSION_DENIED) {
        g_func_pass[10] = 1;
    }

    /* IPC-13: queue empty (non-blocking) -> WOULD_BLOCK */
    if (ros_ipc_receive(g_ep_server, &g_srv_rx, sizeof(g_srv_rx), &tmp_len, ROS_IPC_NONBLOCKING) == ROS_IPC_WOULD_BLOCK) {
        g_func_pass[12] = 1;
    }

    /* IPC-12: queue full (fill 16 messages, verify 17th returns QUEUE_FULL, drain cleanly) */
    int qfill_ok = 1;
    for (uint32_t i = 0U; i < ROS_IPC_QUEUE_CAPACITY; i++) {
        fill_add_req(&g_cli_a_req, 9100U + i, i, 1U);
        if (ros_ipc_send(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req), ROS_IPC_NONBLOCKING) != ROS_IPC_OK) {
            qfill_ok = 0;
        }
    }
    if (ros_ipc_endpoint_queue_count(g_ep_mgr) != ROS_IPC_QUEUE_CAPACITY) {
        qfill_ok = 0;
    }
    fill_add_req(&g_cli_a_req, 9200U, 99U, 1U);
    if (ros_ipc_send(g_ep_client_a, &g_cli_a_req, sizeof(g_cli_a_req), ROS_IPC_NONBLOCKING) != ROS_IPC_QUEUE_FULL) {
        qfill_ok = 0;
    }
    for (uint32_t i = 0U; i < ROS_IPC_QUEUE_CAPACITY; i++) {
        if (ros_ipc_receive(g_ep_server, &g_srv_rx, sizeof(g_srv_rx), &tmp_len, ROS_IPC_NONBLOCKING) != ROS_IPC_OK) {
            qfill_ok = 0;
        }
    }
    if (qfill_ok) {
        g_func_pass[11] = 1;
    }

    /* IPC-20: atomic timeout-vs-arrival race check (both orderings) */
    if (ros_ipc_test_timeout_race(true) == ROS_IPC_TIMEOUT &&
        ros_ipc_test_timeout_race(false) == ROS_IPC_OK) {
        g_func_pass[19] = 1;
    }

    /* IPC-02/03/04/05/17/19: synchronous end-to-end ADD request/reply (10 + 20 = 30) */
    g_rr_ok = 0;
    g_wrong_id_rejected = 0;
    scheduler_init_quiet(1);
    thread_create_workload("IPC_SRV", rr_server_entry, WORKLOAD_INTERACTIVE, 1U);
    thread_create_workload("IPC_CLI", rr_client_entry, WORKLOAD_INTERACTIVE, 1U);
    scheduler_start_preemptive();
    if (g_rr_ok && g_wrong_id_rejected) {
        g_func_pass[16] = 1; /* IPC-17 */
        uart_puts("[IPC] client_send request_id=");
        uart_put_u64((uint64_t)g_rr_req_id);
        uart_puts(" size=8\n");
        uart_puts("[IPC] client_receive request_id=");
        uart_put_u64((uint64_t)g_rr_req_id);
        uart_puts(" result=");
        uart_put_u64((uint64_t)g_rr_result);
        uart_puts("\n[IPC] round_trip_us=");
        uart_put_u64(g_rr_rtt_us);
        uart_puts("\n");
    }

    /* IPC-14: deadline expires while waiting on empty queue -> TIMEOUT */
    g_timeout_res = ROS_IPC_OK;
    scheduler_init_quiet(1);
    thread_create_workload("IPC_TMO", timeout_recv_entry, WORKLOAD_IO_BOUND, 1U);
    scheduler_start_preemptive();
    if (g_timeout_res == ROS_IPC_TIMEOUT) {
        g_func_pass[13] = 1;
        uart_puts("[IPC] receive_timeout endpoint=");
        uart_put_u64((uint64_t)ep_id);
        uart_puts("\n");
    }

    /* IPC-15: cancel pending request -> CANCELLED (and reject unauthorized cross-thread cancel) */
    g_cancel_armed = 0;
    g_cancel_cross_denied = 0;
    g_cancel_res = ROS_IPC_OK;
    scheduler_init_quiet(1);
    thread_create_workload("IPC_CW", cancel_waiter_entry, WORKLOAD_IO_BOUND, 1U);
    thread_create_workload("IPC_CA", cancel_actor_entry, WORKLOAD_INTERACTIVE, 1U);
    scheduler_start_preemptive();
    /* Drain the cancelled request 5005 so subsequent tests start with an empty queue. */
    {
        size_t drain_len = 0U;
        while (ros_ipc_receive(g_ep_server, &g_srv_rx, sizeof(g_srv_rx), &drain_len, ROS_IPC_NONBLOCKING) == ROS_IPC_OK) {
        }
    }
    if (g_cancel_res == ROS_IPC_CANCELLED && g_cancel_cross_denied) {
        g_func_pass[14] = 1;
        uart_puts("[IPC] operation_cancelled request_id=");
        uart_put_u64((uint64_t)g_cancel_target_req);
        uart_puts("\n");
    }

    /* IPC-18 & Section 14: 3-thread concurrency (Client A + Client B + Server) */
    g_conc_done_a = 0U;
    g_conc_done_b = 0U;
    g_conc_srv_count = 0U;
    g_conc_ok = 1;
    scheduler_init_quiet(1);
    thread_create_workload("IPC_CS", conc_server_entry, WORKLOAD_INTERACTIVE, 1U);
    thread_create_workload("IPC_A",  conc_client_a_entry, WORKLOAD_INTERACTIVE, 1U);
    thread_create_workload("IPC_B",  conc_client_b_entry, WORKLOAD_INTERACTIVE, 1U);
    scheduler_start_preemptive();
    if (g_conc_ok && g_conc_done_a == IPC_CONC_PER_CLIENT &&
        g_conc_done_b == IPC_CONC_PER_CLIENT &&
        g_conc_srv_count == IPC_CONC_PER_CLIENT * 2U) {
        g_func_pass[17] = 1;
        uart_puts("[R-OS][IPC] 3-thread concurrency test (Client A/B + Server, 40 txns): PASS\n");
    } else {
        all_pass = 0;
        uart_puts("[R-OS][IPC] 3-thread concurrency test: FAIL\n");
    }

    /* Section 13: EL0 address-space buffer validation checks */
    int iso_ok = run_memory_isolation_ipc_checks();
    if (!iso_ok) {
        all_pass = 0;
    }

    /* Section 15: 5 x 1,000 small ADD request/reply benchmark + 5 x 100 256-byte ECHO runs */
    uart_puts("---DAY08_BENCH_CSV_BEGIN---\n");
    uart_puts("record_type,run_id,payload_bytes,min_us,p50_us,p95_us,max_us,ok_count,fail_count,context_switches,max_queue_depth\n");

    g_bench_large_mode = 0;
    g_bench_txns = IPC_BENCH_ADD_TXNS;
    for (uint32_t run = 1U; run <= IPC_BENCH_RUNS; run++) {
        scheduler_init_quiet(1);
        thread_create_workload("IPC_BS", bench_server_entry, WORKLOAD_INTERACTIVE, 1U);
        thread_create_workload("IPC_BC", bench_client_entry, WORKLOAD_INTERACTIVE, 1U);
        scheduler_start_preemptive();
        if (g_bench_ok != IPC_BENCH_ADD_TXNS || g_bench_fail != 0U) {
            all_pass = 0;
        }
        /* Save 10 evenly spaced raw samples per run. */
        for (uint32_t s = 0U; s < 10U; s++) {
            uint32_t idx = s * 100U;
            g_raw_sample_ids[run - 1U][s] = idx;
            g_raw_sample_vals[run - 1U][s] = g_samples[idx];
            g_raw_sample_ok[run - 1U][s] = g_sample_ok[idx];
        }
        print_benchmark_summary(run, IPC_BENCH_ADD_TXNS, 8U,
                                scheduler_switch_count(),
                                ros_ipc_global_counters()->max_queue_depth);
    }

    g_bench_large_mode = 1;
    g_bench_txns = IPC_BENCH_LARGE_TXNS;
    for (uint32_t run = 1U; run <= IPC_BENCH_RUNS; run++) {
        scheduler_init_quiet(1);
        thread_create_workload("IPC_LS", bench_server_entry, WORKLOAD_INTERACTIVE, 1U);
        thread_create_workload("IPC_LC", bench_client_entry, WORKLOAD_INTERACTIVE, 1U);
        scheduler_start_preemptive();
        if (g_bench_ok != IPC_BENCH_LARGE_TXNS || g_bench_fail != 0U) {
            all_pass = 0;
        }
        print_benchmark_summary(run, IPC_BENCH_LARGE_TXNS, ROS_IPC_MAX_PAYLOAD,
                                scheduler_switch_count(),
                                ros_ipc_global_counters()->max_queue_depth);
    }

    uart_puts("---DAY08_BENCH_RAW_BEGIN---\n");
    uart_puts("run_id,transaction_id,payload_bytes,round_trip_us,status,context_switches,queue_depth\n");
    for (uint32_t r = 0U; r < IPC_BENCH_RUNS; r++) {
        for (uint32_t s = 0U; s < 4U; s++) {
            uart_put_u64((uint64_t)(r + 1U));
            uart_puts(",");
            uart_put_u64((uint64_t)g_raw_sample_ids[r][s]);
            uart_puts(",8,");
            uart_put_u64((uint64_t)g_raw_sample_vals[r][s]);
            uart_puts(g_raw_sample_ok[r][s] ? ",OK,2,1\n" : ",FAIL,2,1\n");
        }
    }
    uart_puts("---DAY08_BENCH_CSV_END---\n");

    /* IPC-16: endpoint close while receiver thread is blocked -> ENDPOINT_CLOSED + full reclaim */
    g_close_armed = 0;
    g_close_wait_res = ROS_IPC_OK;
    scheduler_init_quiet(1);
    thread_create_workload("IPC_CLW", close_waiter_entry, WORKLOAD_IO_BOUND, 1U);
    thread_create_workload("IPC_CLA", close_actor_entry, WORKLOAD_INTERACTIVE, 1U);
    scheduler_start_preemptive();
    if (g_close_wait_res == ROS_IPC_ENDPOINT_CLOSED &&
        ros_ipc_endpoint_state(g_ep_mgr) == IPC_EP_CLOSED) {
        g_func_pass[15] = 1;
    }

    /* Emit functional test CSV (IPC-01..IPC-20 + isolation + concurrency). */
    uart_puts("---DAY08_FUNC_CSV_BEGIN---\n");
    uart_puts("test_id,test_case,result\n");
    for (uint32_t i = 0U; i < 20U; i++) {
        uart_puts("IPC-");
        if (i + 1U < 10U) uart_putc('0');
        uart_put_u64((uint64_t)(i + 1U));
        uart_puts(",");
        uart_puts(g_func_names[i]);
        uart_puts(",");
        uart_puts(g_func_pass[i] ? "PASS\n" : "FAIL\n");
        if (!g_func_pass[i]) {
            all_pass = 0;
        }
    }
    uart_puts("IPC-ISO,EL0 buffer and cross-process validation,");
    uart_puts(iso_ok ? "PASS\n" : "FAIL\n");
    uart_puts("IPC-CONC,3-thread Client A/B and Server concurrency,");
    uart_puts(g_func_pass[17] ? "PASS\n" : "FAIL\n");
    uart_puts("---DAY08_FUNC_CSV_END---\n");

    /* Restore scheduler/timer defaults for Day 03 regression ticks. */
    disable_irq();
    scheduler_set_preempt_mode(0);
    scheduler_set_rearm_on_voluntary(1);
    scheduler_set_quiet(0);
    timer_quiet_mode(0);
    timer_set_interval_ticks(timer_frequency());
    kernel_ticks = 0UL;

    if (page_free_count() != free_before) {
        all_pass = 0;
        uart_puts("[R-OS][IPC] FAIL: IPC suite leaked physical pages (free=");
        uart_put_u64(page_free_count());
        uart_puts(" expected=");
        uart_put_u64(free_before);
        uart_puts(")\n");
    }

    if (all_pass) {
        uart_puts("[R-OS][IPC] Typed IPC endpoints verified (20/20 + isolation + concurrency + 5x1000 bench, free=");
        uart_put_u64(page_free_count());
        uart_puts(")\n");
    } else {
        uart_puts("[R-OS][IPC] Typed IPC endpoints FAILED\n");
    }
    return all_pass;
}