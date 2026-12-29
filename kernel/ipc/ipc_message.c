#include <stdint.h>
#include <stdbool.h>
#include "ipc_internal.h"

const char *ros_ipc_status_name(ros_ipc_status_t status)
{
    switch (status) {
    case ROS_IPC_OK:                  return "OK";
    case ROS_IPC_INVALID_HANDLE:      return "INVALID_HANDLE";
    case ROS_IPC_PERMISSION_DENIED:   return "PERMISSION_DENIED";
    case ROS_IPC_MESSAGE_TOO_LARGE:   return "MESSAGE_TOO_LARGE";
    case ROS_IPC_INVALID_MESSAGE:     return "INVALID_MESSAGE";
    case ROS_IPC_UNSUPPORTED_VERSION: return "UNSUPPORTED_VERSION";
    case ROS_IPC_QUEUE_FULL:          return "QUEUE_FULL";
    case ROS_IPC_WOULD_BLOCK:         return "WOULD_BLOCK";
    case ROS_IPC_TIMEOUT:             return "TIMEOUT";
    case ROS_IPC_CANCELLED:           return "CANCELLED";
    case ROS_IPC_ENDPOINT_CLOSED:     return "ENDPOINT_CLOSED";
    case ROS_IPC_NO_MEMORY:           return "NO_MEMORY";
    case ROS_IPC_INVALID_STATE:       return "INVALID_STATE";
    default:                          return "UNKNOWN";
    }
}

ros_ipc_status_t ipc_validate_message(const void *msg, size_t msg_size,
                                      bool expect_reply, const ros_ipc_header_t **out_hdr)
{
    if (msg == (const void *)0 || msg_size < sizeof(ros_ipc_header_t)) {
        return ROS_IPC_INVALID_MESSAGE;
    }

    const ros_ipc_header_t *hdr = (const ros_ipc_header_t *)msg;

    if (hdr->version != ROS_IPC_VERSION_1) {
        return ROS_IPC_UNSUPPORTED_VERSION;
    }
    if ((hdr->flags & ~ROS_IPC_FLAG_VALID_MASK) != 0U) {
        return ROS_IPC_INVALID_MESSAGE;
    }
    if (hdr->payload_length > ROS_IPC_MAX_PAYLOAD) {
        return ROS_IPC_MESSAGE_TOO_LARGE;
    }
    if (msg_size > (sizeof(ros_ipc_header_t) + ROS_IPC_MAX_PAYLOAD)) {
        return ROS_IPC_MESSAGE_TOO_LARGE;
    }
    if (msg_size != (sizeof(ros_ipc_header_t) + (size_t)hdr->payload_length)) {
        return ROS_IPC_INVALID_MESSAGE;
    }

    bool is_reply_flag = ((hdr->flags & ROS_IPC_FLAG_REPLY) != 0U);
    if (expect_reply != is_reply_flag) {
        return ROS_IPC_INVALID_MESSAGE;
    }

    if (hdr->interface_id == ROS_IPC_IFACE_ADD) {
        if (!expect_reply) {
            if (hdr->message_type != ROS_IPC_MSG_ADD_REQ ||
                hdr->payload_length != (uint32_t)sizeof(ros_add_request_t)) {
                return ROS_IPC_INVALID_MESSAGE;
            }
        } else {
            if (hdr->message_type != ROS_IPC_MSG_ADD_RESP ||
                hdr->payload_length != (uint32_t)sizeof(ros_add_response_t)) {
                return ROS_IPC_INVALID_MESSAGE;
            }
        }
    } else if (hdr->interface_id == ROS_IPC_IFACE_ECHO) {
        if (!expect_reply) {
            if (hdr->message_type != ROS_IPC_MSG_BYTES_REQ) {
                return ROS_IPC_INVALID_MESSAGE;
            }
        } else {
            if (hdr->message_type != ROS_IPC_MSG_BYTES_RESP) {
                return ROS_IPC_INVALID_MESSAGE;
            }
        }
    } else {
        return ROS_IPC_INVALID_MESSAGE;
    }

    if (out_hdr != (const ros_ipc_header_t **)0) {
        *out_hdr = hdr;
    }
    return ROS_IPC_OK;
}