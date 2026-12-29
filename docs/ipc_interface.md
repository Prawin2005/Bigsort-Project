# R OS Day 08 — Typed IPC Interface Contract

**ABI Target:** AArch64 (`ELF64`, little-endian), natural alignment, fixed-width integers, no user pointers inside message bodies.  
**Configuration Limits ([ipc_config.h](../include/ipc_config.h)):** `ROS_IPC_MAX_PAYLOAD = 256` bytes, `ROS_IPC_QUEUE_CAPACITY = 16` messages (two non-contiguous 4 KB pages, 8 slots/page × 288 bytes/slot).

---

## 1. Versioned Message Header (`16` bytes)

```c
typedef struct {
    uint16_t interface_id;   /* offset 0: service interface identifier */
    uint16_t version;        /* offset 2: ROS_IPC_VERSION_1 = 0x0001 */
    uint16_t message_type;   /* offset 4: request/response discriminant */
    uint16_t flags;          /* offset 6: 0x0000 = request, 0x0001 = reply */
    uint32_t request_id;     /* offset 8: unique transaction correlation ID */
    uint32_t payload_length; /* offset 12: exact payload bytes (<= 256) */
} ros_ipc_header_t;
```

### Registered Interfaces & Message Types

| Interface | `interface_id` | Version | Message Type | Flags | Exact Payload Size |
| :--- | :---: | :---: | :--- | :---: | :---: |
| Addition Service | `0x0001` (`ROS_IPC_IFACE_ADD`) | `0x0001` | `ROS_IPC_MSG_ADD_REQ` (`0x0001`) | `0x0000` | `8` bytes (`ros_add_request_t`) |
| Addition Service | `0x0001` (`ROS_IPC_IFACE_ADD`) | `0x0001` | `ROS_IPC_MSG_ADD_RESP` (`0x0002`) | `0x0001` | `8` bytes (`ros_add_response_t`) |
| Echo Service | `0x0002` (`ROS_IPC_IFACE_ECHO`) | `0x0001` | `ROS_IPC_MSG_BYTES_REQ` (`0x0003`) | `0x0000` | `0..256` bytes |
| Echo Service | `0x0002` (`ROS_IPC_IFACE_ECHO`) | `0x0001` | `ROS_IPC_MSG_BYTES_RESP` (`0x0004`) | `0x0001` | `0..256` bytes |

```c
typedef struct {
    uint32_t value_a;
    uint32_t value_b;
} ros_add_request_t;   /* 8 bytes */

typedef struct {
    int32_t result;
    int32_t status;
} ros_add_response_t;  /* 8 bytes */
```

---

## 2. Handles, Rights & Endpoint Lifecycle

- **Opaque handles (`ros_ipc_handle_t`):** `(slot, generation, rights)` validated against kernel-owned `g_handles[32]`; caller-supplied `rights` are never trusted alone.
- **Rights bitmask:**
  - `IPC_RIGHT_SEND` (`1U << 0`)
  - `IPC_RIGHT_RECEIVE` (`1U << 1`)
  - `IPC_RIGHT_MANAGE` (`1U << 2`)
- **Capability attenuation:** `ros_ipc_handle_derive()` only grants rights that are a subset of both the parent handle and endpoint permissions; escalation returns `ROS_IPC_PERMISSION_DENIED`.
- **Reply correlation (`ros_ipc_reply_token_t`):** Server receives `(txn_slot, txn_gen, request_id, client_tid)` via `ros_ipc_receive_request()` and completes only that matching pending transaction via `ros_ipc_reply()`.
- **Lifecycle states:** `IPC_EP_CREATED` → `IPC_EP_ACTIVE` → `IPC_EP_CLOSING` (rejects new ops, resolves all waiters with `ROS_IPC_ENDPOINT_CLOSED`) → `IPC_EP_CLOSED` (frees queue pages & revokes handles when `ref_count == 0`).

---

## 3. Core Kernel API ([ipc.h](../include/ipc.h))

- `ros_ipc_endpoint_create(initial_rights, activate_now, &out_handle, &out_ep_id)`
- `ros_ipc_endpoint_activate(manage_handle)` / `ros_ipc_endpoint_close(manage_handle)`
- `ros_ipc_handle_derive(parent_handle, target_tid, rights_mask, &out_handle)` / `ros_ipc_handle_revoke(manage_handle, target)`
- `ros_ipc_send(endpoint, message, message_size, deadline)`
- `ros_ipc_receive(endpoint, buffer, buffer_size, &received_size, deadline)`
- `ros_ipc_call(endpoint, req, req_size, reply_buf, reply_cap, &reply_size, &out_req_id, deadline)`
- `ros_ipc_receive_request(endpoint, buffer, buffer_size, &received_size, &out_token, deadline)`
- `ros_ipc_reply(token, response, response_size)`
- `ros_ipc_cancel_request(request_id)` (owner-checked; returns `ROS_IPC_PERMISSION_DENIED` on cross-thread attempts)
- `ros_ipc_validate_buffer_for_space(address_space, addr, len, write_access)`

Deadlines are absolute timestamps in the `CNTVCT_EL0` domain (`0` = non-blocking, `UINT64_MAX` = wait forever).

---

## 4. Error Contract ([ipc_status.h](../include/ipc_status.h))

| Status Code | Meaning |
| :--- | :--- |
| `ROS_IPC_OK` | Operation completed successfully |
| `ROS_IPC_INVALID_HANDLE` | Out-of-range, stale generation, closed, or revoked handle/token |
| `ROS_IPC_PERMISSION_DENIED` | Missing right, wrong owner, rights escalation, or cross-thread cancel |
| `ROS_IPC_MESSAGE_TOO_LARGE` | Payload > 256 bytes or destination buffer smaller than message |
| `ROS_IPC_INVALID_MESSAGE` | Bad buffer range/permissions, bad size/type/flags, or wrong `request_id` |
| `ROS_IPC_UNSUPPORTED_VERSION` | `hdr->version != ROS_IPC_VERSION_1` |
| `ROS_IPC_QUEUE_FULL` | Queue at 16-message cap in non-blocking mode |
| `ROS_IPC_WOULD_BLOCK` | Queue empty or call cannot block in non-blocking mode |
| `ROS_IPC_TIMEOUT` | Deadline reached before completion (or already expired) |
| `ROS_IPC_CANCELLED` | Pending operation explicitly cancelled |
| `ROS_IPC_ENDPOINT_CLOSED` | Endpoint is `CLOSING` or `CLOSED` |
| `ROS_IPC_NO_MEMORY` | Bounded pool/page exhaustion |
| `ROS_IPC_INVALID_STATE` | Illegal lifecycle or transaction state transition |
