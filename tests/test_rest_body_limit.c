                                                                                           
                                                                  
                                                                    
#include <glib.h>
#include <gio/gio.h>
#include <libsoup/soup.h>
#include <string.h>
#include "../src/api/rest_body_limit.h"

#define MIB (1024 * 1024)

typedef struct { gint calls; gsize body_len; } Seen;

static void
count_handler(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server; (void)path; (void)query;
    Seen *seen = data;
    seen->calls++;
    seen->body_len = (gsize)soup_server_message_get_request_body(msg)->length;
    soup_server_message_set_status(msg, 200, NULL);
}

typedef struct { guint16 port; const gchar *request_line; gboolean chunked, expect_continue, closed; gsize total, sent; GString *response; gint done; } Raw;

static gpointer
raw_client(gpointer data)
{
    Raw *r = data;
    g_autoptr(GSocketClient) client = g_socket_client_new();
    g_autoptr(GSocketConnection) conn = g_socket_client_connect_to_host(client, "127.0.0.1", r->port, NULL, NULL);
    g_assert_nonnull(conn);
    g_socket_set_timeout(g_socket_connection_get_socket(conn), 3);
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(conn));
    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(conn));
    g_autofree gchar *length = g_strdup_printf("Content-Length: %zu\r\n", r->total);
    g_autofree gchar *head = g_strdup_printf("%s HTTP/1.1\r\nHost: a\r\n%s%s\r\n", r->request_line,
                                             r->chunked ? "Transfer-Encoding: chunked\r\n" : length,
                                             r->expect_continue ? "Expect: 100-continue\r\n" : "");
    gboolean ok = g_output_stream_write_all(out, head, strlen(head), NULL, NULL, NULL);
    static gchar block[65536];
    memset(block, 'a', sizeof block);
    while (ok && !r->expect_continue && r->sent < r->total) {                                      
        gsize n = MIN(sizeof block, r->total - r->sent);
        g_autofree gchar *size = g_strdup_printf("%zx\r\n", n);
        if (r->chunked) ok = g_output_stream_write_all(out, size, strlen(size), NULL, NULL, NULL);
        if (ok) ok = g_output_stream_write_all(out, block, n, NULL, NULL, NULL);
        if (ok && r->chunked) ok = g_output_stream_write_all(out, "\r\n", 2, NULL, NULL, NULL);
        if (ok) r->sent += n;
    }
    if (ok && r->chunked && !r->expect_continue) g_output_stream_write_all(out, "0\r\n\r\n", 5, NULL, NULL, NULL);
    gchar buf[4096];
    gssize got;
    g_autoptr(GError) read_error = NULL;
    while ((got = g_input_stream_read(in, buf, sizeof buf, NULL, &read_error)) > 0) {
        g_string_append_len(r->response, buf, got);
        if (g_str_has_prefix(r->response->str, "HTTP/1.1 200") && strstr(r->response->str, "\r\n\r\n")) break;
    }
                                                   
    r->closed = got == 0 || (got < 0 && !g_error_matches(read_error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT));
    g_atomic_int_set(&r->done, 1);
    g_main_context_wakeup(NULL);
    return NULL;
}

static void
ignore_websocket(SoupServer *server, SoupServerMessage *msg, const char *path, SoupWebsocketConnection *conn, gpointer data)
{
    (void)server; (void)msg; (void)path; (void)data;
    g_object_set_data_full(G_OBJECT(server), "ws", g_object_ref(conn), g_object_unref);
}

static void
run_request_to(const gchar *request_line, gboolean chunked, gsize total, gboolean accepted, gboolean expect_continue)
{
    Seen seen = {0};
    g_autoptr(SoupServer) server = soup_server_new(NULL, NULL);
    g_autoptr(GError) error = NULL;
                                                   
    soup_server_add_handler(server, "/api/v1", count_handler, &seen, NULL);
    soup_server_add_websocket_handler(server, "/api/v1/ws/events", NULL, NULL, ignore_websocket, NULL, NULL);
    soup_server_add_websocket_handler(server, "/api/v1/ws/vnc", NULL, NULL, ignore_websocket, NULL, NULL);
    pcv_rest_body_limit_install(server);
    g_assert_true(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error));
    GSList *uris = soup_server_get_uris(server);
    Raw r = { .port = (guint16)g_uri_get_port(uris->data), .request_line = request_line, .chunked = chunked, .expect_continue = expect_continue,
              .total = total, .response = g_string_new(NULL) };
    GThread *thread = g_thread_new("raw-client", raw_client, &r);
    while (!g_atomic_int_get(&r.done))
        g_main_context_iteration(NULL, TRUE);
    g_thread_join(thread);

    if (accepted) {
        g_assert_cmpint(seen.calls, ==, 1);
        g_assert_cmpuint(seen.body_len, ==, total);
        g_assert_true(g_str_has_prefix(r.response->str, "HTTP/1.1 200"));
    } else {
        g_assert_cmpint(seen.calls, ==, 0);
        if (total > 4 * MIB)                                            
            g_assert_cmpuint(r.sent, <, total / 2);
        g_assert_true(g_str_has_prefix(r.response->str, "HTTP/1.1 400"));
        g_assert_nonnull(strstr(r.response->str, "Connection: close\r\n"));
        g_assert_nonnull(strstr(r.response->str, "X-Frame-Options: SAMEORIGIN\r\n"));
        g_assert_null(strstr(r.response->str, "100 Continue"));
        g_assert_true(r.closed);                               
    }
    soup_server_disconnect(server);
    while (g_main_context_pending(NULL))
        g_main_context_iteration(NULL, FALSE);
    g_slist_free_full(uris, (GDestroyNotify)g_uri_unref);
    g_string_free(r.response, TRUE);
}

static void run_request(gboolean chunked, gsize total, gboolean accepted, gboolean expect_continue)
{
    run_request_to("POST /api/v1/x", chunked, total, accepted, expect_continue);
}
static void run_case(gboolean chunked, gsize total, gboolean accepted) { run_request(chunked, total, accepted, FALSE); }

static void test_declared_length(void)
{
    run_case(FALSE, 32 * MIB, FALSE);
    run_case(FALSE, MIB + 1, FALSE);
    run_case(FALSE, MIB, TRUE);
}
static void test_chunked(void)
{
    run_case(TRUE, 32 * MIB, FALSE);
    run_case(TRUE, MIB + 1, FALSE);
    run_case(TRUE, MIB, TRUE);
}
                                                                       
static void test_expect_continue(void) { run_request(FALSE, 32 * MIB, FALSE, TRUE); }

                                                                   
static void test_paths_without_prefix_handler(void)
{
    static const gchar *const lines[] = { "POST /api/v1/ws/events", "GET /api/v1/ws/events/sub", "GET /api/v1/ws/vnc",
                                         "OPTIONS *" };
    for (guint i = 0; i < G_N_ELEMENTS(lines); i++) {
        run_request_to(lines[i], FALSE, 32 * MIB, FALSE, FALSE);
        run_request_to(lines[i], TRUE, 32 * MIB, FALSE, FALSE);
    }
}

typedef struct { SoupWebsocketConnection *conn; GError *error; gboolean done; } WsResult;
static void ws_connected(GObject *src, GAsyncResult *res, gpointer data)
{
    WsResult *w = data;
    w->conn = soup_session_websocket_connect_finish(SOUP_SESSION(src), res, &w->error);
    w->done = TRUE;
}
                           
static void test_websocket_still_connects(void)
{
    g_autoptr(SoupServer) server = soup_server_new(NULL, NULL);
    g_autoptr(GError) error = NULL;
    soup_server_add_websocket_handler(server, "/api/v1/ws/events", NULL, NULL, ignore_websocket, NULL, NULL);
    pcv_rest_body_limit_install(server);
    g_assert_true(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error));
    GSList *uris = soup_server_get_uris(server);
    g_autofree gchar *uri = g_strdup_printf("ws://127.0.0.1:%d/api/v1/ws/events", g_uri_get_port(uris->data));
    g_autoptr(SoupSession) session = soup_session_new();
    g_autoptr(SoupMessage) msg = soup_message_new("GET", uri);
    WsResult w = {0};
    soup_session_websocket_connect_async(session, msg, NULL, NULL, G_PRIORITY_DEFAULT, NULL, ws_connected, &w);
    while (!w.done)
        g_main_context_iteration(NULL, TRUE);
    g_assert_no_error(w.error);
    g_assert_nonnull(w.conn);
    g_object_unref(w.conn);
    soup_server_disconnect(server);
    while (g_main_context_pending(NULL))
        g_main_context_iteration(NULL, FALSE);
    g_slist_free_full(uris, (GDestroyNotify)g_uri_unref);
}

void test_rest_body_limit_register(void)
{
    g_test_add_func("/rest_body_limit/paths_without_prefix_handler", test_paths_without_prefix_handler);
    g_test_add_func("/rest_body_limit/websocket_still_connects", test_websocket_still_connects);
    g_test_add_func("/rest_body_limit/declared_length", test_declared_length);
    g_test_add_func("/rest_body_limit/chunked", test_chunked);
    g_test_add_func("/rest_body_limit/expect_continue", test_expect_continue);
}
