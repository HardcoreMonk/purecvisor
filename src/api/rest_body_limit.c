                           
                                                                                
                                                                                
                                                                                
                                                                 
                                                                          
                                  
  
                       
                                                                       
          
#include "rest_body_limit.h"
#include "rest_internal.h"
#include "rest_response.h"
#include "utils/pcv_log.h"

#define RECEIVED_KEY "pcv-rest-body-received"

static void
_close_oversize(SoupServerMessage *msg, const char *how)
{
    PCV_LOG_WARN(REST_LOG_DOM, "request body over %d bytes (%s) — closing", REST_MAX_BODY, how);
    pcv_rest_add_security_headers(msg);
    soup_message_headers_replace(soup_server_message_get_response_headers(msg), "Connection", "close");
    soup_server_message_set_status(msg, SOUP_STATUS_BAD_REQUEST, NULL);
    GSocket *socket = soup_server_message_get_socket(msg);
    if (socket)
        g_socket_shutdown(socket, TRUE, FALSE, NULL);
}

static void
_count_chunk(SoupServerMessage *msg, GBytes *chunk, gpointer data)
{
    (void)data;
    gsize before = GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(msg), RECEIVED_KEY));
    if (before > (gsize)REST_MAX_BODY)
        return;               
    gsize now = before + g_bytes_get_size(chunk);
    g_object_set_data(G_OBJECT(msg), RECEIVED_KEY, GSIZE_TO_POINTER(now));
    if (now > (gsize)REST_MAX_BODY)
        _close_oversize(msg, "received");
}

                      
static void
_on_headers(SoupServerMessage *msg, gpointer data)
{
    (void)data;
    SoupMessageHeaders *headers = soup_server_message_get_request_headers(msg);
    if (soup_message_headers_get_encoding(headers) == SOUP_ENCODING_CONTENT_LENGTH &&
        soup_message_headers_get_content_length(headers) > REST_MAX_BODY) {
        g_object_set_data(G_OBJECT(msg), RECEIVED_KEY, GSIZE_TO_POINTER((gsize)REST_MAX_BODY + 1));
        _close_oversize(msg, "declared");
        return;
    }
    g_signal_connect(msg, "got-chunk", G_CALLBACK(_count_chunk), NULL);
}

                                                                       
                                                                           
static void
_on_request_started(SoupServer *server, SoupServerMessage *msg, gpointer data)
{
    (void)server; (void)data;
    g_signal_connect(msg, "got-headers", G_CALLBACK(_on_headers), NULL);
}

void
pcv_rest_body_limit_install(SoupServer *server)
{
    g_signal_connect(server, "request-started", G_CALLBACK(_on_request_started), NULL);
}
