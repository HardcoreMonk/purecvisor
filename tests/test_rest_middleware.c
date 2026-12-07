                                                                                         
                                                                                   
                                                                                     
                                                                  
                         
   
                               
                                                              
  
                                                                               
                 
                                                                               
                                                     
                
  
                          
                                                
                                                         
                     
                                  
  
                
                             
                                           
                                  
  
                     
                              
                                
                             
                                
  
                                                          
                                                              
                                                                               
   
#include <glib.h>
#include <string.h>
#include "../src/api/rest_client_identity.h"
#include "../src/api/rest_middleware.h"
#include "../src/api/rest_response.h"
#include <libsoup/soup.h>

void pcv_test_capture_proxy_consumers(const gchar *forwarded_ip,
                                      gchar **audit_address,
                                      gchar **rate_key);

                                                              

static void test_rate_limit_auth_strict(void) {
                                               
    gint l = pcv_get_endpoint_rate_limit("/api/v1/auth/token", "POST");
    g_assert_cmpint(l, >, 0);
    g_assert_cmpint(l, <=, 600);              
}

static void test_rate_limit_metrics_loose(void) {
                                                
    gint l = pcv_get_endpoint_rate_limit("/api/v1/metrics", "GET");
    g_assert_cmpint(l, >=, 600);
}

static void test_rate_limit_default(void) {
    gint l = pcv_get_endpoint_rate_limit("/api/v1/vms", "GET");
    g_assert_cmpint(l, >, 0);
}

static void test_rate_limit_null_safe(void) {
                      
    gint l = pcv_get_endpoint_rate_limit(NULL, NULL);
    g_assert_cmpint(l, >=, 0);
}

static void test_rate_limit_bucket_is_endpoint_scoped(void) {
                                                  
                                                    
    gchar *auth_key = pcv_build_rate_limit_key("127.0.0.1",
                                               "/api/v1/auth/token",
                                               "POST");
    gchar *vm_key = pcv_build_rate_limit_key("127.0.0.1",
                                             "/api/v1/vms",
                                             "GET");
    g_assert_nonnull(auth_key);
    g_assert_nonnull(vm_key);
    g_assert_cmpstr(auth_key, !=, vm_key);
    g_assert_true(g_str_has_prefix(auth_key, "127.0.0.1:auth"));
    g_free(auth_key);
    g_free(vm_key);
}

static void test_forwarded_clients_have_distinct_rate_buckets(void) {
    g_autofree gchar *first_ip = NULL;
    g_autofree gchar *second_ip = NULL;
    g_autofree gchar *first_key = NULL;
    g_autofree gchar *second_key = NULL;

    pcv_test_capture_proxy_consumers(
        "198.51.100.20", &first_ip, &first_key);
    pcv_test_capture_proxy_consumers(
        "198.51.100.21", &second_ip, &second_key);

    g_assert_cmpstr(first_key, !=, second_key);
    g_assert_true(g_str_has_prefix(first_key, "198.51.100.20:"));
    g_assert_true(g_str_has_prefix(second_key, "198.51.100.21:"));
}

                                                          

static void test_rpc_timeout_default(void) {
    gint t = pcv_get_rpc_timeout("vm.list");
    g_assert_cmpint(t, >, 0);
}

static void test_rpc_timeout_long_running(void) {
                                                      
    g_assert_cmpint(pcv_get_rpc_timeout("vm.inspect"), ==, 35);

    gint normal = pcv_get_rpc_timeout("vm.list");
    gint heavy  = pcv_get_rpc_timeout("vm.create");
                                  
    g_assert_cmpint(heavy, >=, normal);
}

static void test_rpc_timeout_hostkey_scan(void) {
    g_assert_cmpint(pcv_get_rpc_timeout("backup.replication.hostkey.scan"), ==, 40);
    g_assert_cmpint(pcv_get_rpc_timeout("backup.replication.hostkey.trust"), ==, 40);
    g_assert_cmpint(pcv_get_rpc_timeout("backup.replication.hostkey.list"), ==, pcv_get_rpc_timeout("vm.list"));
    g_assert_cmpint(pcv_get_rpc_timeout("backup.replicate"), ==, pcv_get_rpc_timeout("vm.list"));
}


static void test_rpc_timeout_guest_exec(void) {
    g_assert_cmpint(pcv_get_rpc_timeout("vm.guest.exec"), ==, 20);
    g_assert_cmpint(pcv_get_rpc_timeout("vm.guest.ping"), ==, pcv_get_rpc_timeout("vm.list"));
}

static void test_rpc_timeout_dlq_retry(void) {
    g_assert_cmpint(pcv_get_rpc_timeout("webhook.dlq.retry"), ==, 70);
    g_assert_cmpint(pcv_get_rpc_timeout("webhook.dlq.list"), ==, pcv_get_rpc_timeout("vm.list"));
}

static void test_rpc_timeout_null_safe(void) {
    gint t = pcv_get_rpc_timeout(NULL);
    g_assert_cmpint(t, >=, 0);
}

                                                              

static void test_etag_compute_basic(void) {
    const gchar *body = "{\"hello\":\"world\"}";
    gchar *etag = pcv_compute_etag(body, strlen(body));
    g_assert_nonnull(etag);
    g_assert_cmpuint(strlen(etag), >, 0);
    g_free(etag);
}

static void test_etag_deterministic(void) {
    const gchar *body = "{\"a\":1}";
    gchar *e1 = pcv_compute_etag(body, strlen(body));
    gchar *e2 = pcv_compute_etag(body, strlen(body));
    g_assert_cmpstr(e1, ==, e2);                       
    g_free(e1); g_free(e2);
}

static void test_etag_different_for_different_body(void) {
    gchar *e1 = pcv_compute_etag("{\"a\":1}", 7);
    gchar *e2 = pcv_compute_etag("{\"a\":2}", 7);
    g_assert_cmpstr(e1, !=, e2);
    g_free(e1); g_free(e2);
}

static void test_etag_empty_body(void) {
    gchar *e = pcv_compute_etag("", 0);
                          
    if (e) { g_assert_cmpuint(strlen(e), >, 0); g_free(e); }
}

extern gboolean pcv_rest_hsts_enabled;

static void
error_handler(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server; (void)path; (void)query; (void)data;
    pcv_rest_error(msg, 403, "FORBIDDEN", "Insufficient permissions");
}

typedef struct { gchar *uri; SoupMessage *msg; GBytes *body; gint done; } ErrorRequest;

static gpointer
send_error_request(gpointer data)
{
    ErrorRequest *r = data;
    g_autoptr(SoupSession) session = soup_session_new();
    g_autoptr(GError) error = NULL;
    r->body = soup_session_send_and_read(session, r->msg, NULL, &error);
    g_assert_no_error(error);
    g_atomic_int_set(&r->done, 1);
    g_main_context_wakeup(NULL);
    return NULL;
}

static void test_error_response_has_security_headers(void) {
    for (guint hsts = 0; hsts < 2; hsts++) {
        gboolean saved = pcv_rest_hsts_enabled;
        pcv_rest_hsts_enabled = hsts != 0;
        g_autoptr(SoupServer) server = soup_server_new(NULL, NULL);
        g_autoptr(GError) error = NULL;
        soup_server_add_handler(server, NULL, error_handler, NULL, NULL);
        g_assert_true(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error));
        GSList *uris = soup_server_get_uris(server);
        ErrorRequest r = { .uri = g_uri_to_string(uris->data) };
        r.msg = soup_message_new("GET", r.uri);
        GThread *thread = g_thread_new("rest-error-client", send_error_request, &r);
        while (!g_atomic_int_get(&r.done))
            g_main_context_iteration(NULL, TRUE);
        g_thread_join(thread);

        SoupMessageHeaders *h = soup_message_get_response_headers(r.msg);
        g_assert_cmpuint(soup_message_get_status(r.msg), ==, 403);
        const gchar *body = "{\"error\":{\"code\":\"FORBIDDEN\",\"message\":\"Insufficient permissions\"}}";
        g_assert_cmpmem(g_bytes_get_data(r.body, NULL), g_bytes_get_size(r.body), body, strlen(body));
        static const gchar *const expected[][2] = {
            {"X-Content-Type-Options", "nosniff"},
            {"X-Frame-Options", "SAMEORIGIN"},
            {"X-XSS-Protection", "1; mode=block"},
            {"Referrer-Policy", "strict-origin-when-cross-origin"},
            {"Permissions-Policy", "camera=(), microphone=(), geolocation=()"},
            {"Cache-Control", "no-store"},
        };
        for (guint i = 0; i < G_N_ELEMENTS(expected); i++)
            g_assert_cmpstr(soup_message_headers_get_one(h, expected[i][0]), ==, expected[i][1]);
        const gchar *csp = soup_message_headers_get_one(h, "Content-Security-Policy");
        g_assert_nonnull(csp);
        g_assert_true(g_str_has_prefix(csp, "default-src 'self';"));
        g_assert_null(soup_message_headers_get_one(h, "ETag"));
        g_assert_cmpint(soup_message_headers_get_one(h, "Strict-Transport-Security") != NULL, ==, hsts != 0);

        soup_server_disconnect(server);
        while (g_main_context_pending(NULL))
            g_main_context_iteration(NULL, FALSE);
        g_slist_free_full(uris, (GDestroyNotify)g_uri_unref);
        g_bytes_unref(r.body);
        g_object_unref(r.msg);
        g_free(r.uri);
        pcv_rest_hsts_enabled = saved;
    }
}

static void
send_json_handler(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server; (void)path; (void)query;
    pcv_rest_send_json(msg, GPOINTER_TO_UINT(data), "{\"x\":1}");
}

static void test_send_json_etag_only_for_get_200(void) {
    static const guint statuses[] = { 200, 400, 404 };
    for (guint i = 0; i < G_N_ELEMENTS(statuses); i++) {
        g_autoptr(SoupServer) server = soup_server_new(NULL, NULL);
        g_autoptr(GError) error = NULL;
        soup_server_add_handler(server, NULL, send_json_handler, GUINT_TO_POINTER(statuses[i]), NULL);
        g_assert_true(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error));
        GSList *uris = soup_server_get_uris(server);
        ErrorRequest r = { .uri = g_uri_to_string(uris->data) };
        r.msg = soup_message_new("GET", r.uri);
        GThread *thread = g_thread_new("rest-json-client", send_error_request, &r);
        while (!g_atomic_int_get(&r.done))
            g_main_context_iteration(NULL, TRUE);
        g_thread_join(thread);
        SoupMessageHeaders *h = soup_message_get_response_headers(r.msg);
        g_assert_cmpuint(soup_message_get_status(r.msg), ==, statuses[i]);
        if (statuses[i] == 200) {
            g_assert_nonnull(soup_message_headers_get_one(h, "ETag"));
        } else {
            g_assert_null(soup_message_headers_get_one(h, "ETag"));
            g_assert_cmpstr(soup_message_headers_get_one(h, "Cache-Control"), ==, "no-store");
        }
        soup_server_disconnect(server);
        while (g_main_context_pending(NULL))
            g_main_context_iteration(NULL, FALSE);
        g_slist_free_full(uris, (GDestroyNotify)g_uri_unref);
        g_bytes_unref(r.body);
        g_object_unref(r.msg);
        g_free(r.uri);
    }
}

static void test_send_json_304_keeps_security_headers(void) {
    g_autoptr(SoupServer) server = soup_server_new(NULL, NULL);
    g_autoptr(GError) error = NULL;
    soup_server_add_handler(server, NULL, send_json_handler, GUINT_TO_POINTER(200), NULL);
    g_assert_true(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, &error));
    GSList *uris = soup_server_get_uris(server);
    g_autofree gchar *uri = g_uri_to_string(uris->data);
    g_autofree gchar *etag = NULL;
    for (guint round = 0; round < 2; round++) {
        ErrorRequest r = { .uri = (gchar *)uri };
        r.msg = soup_message_new("GET", uri);
        if (etag)
            soup_message_headers_replace(soup_message_get_request_headers(r.msg), "If-None-Match", etag);
        GThread *thread = g_thread_new("rest-304-client", send_error_request, &r);
        while (!g_atomic_int_get(&r.done))
            g_main_context_iteration(NULL, TRUE);
        g_thread_join(thread);
        SoupMessageHeaders *h = soup_message_get_response_headers(r.msg);
        g_assert_cmpuint(soup_message_get_status(r.msg), ==, round ? 304 : 200);
        g_assert_cmpstr(soup_message_headers_get_one(h, "X-Content-Type-Options"), ==, "nosniff");
        g_assert_cmpstr(soup_message_headers_get_one(h, "X-Frame-Options"), ==, "SAMEORIGIN");
        g_assert_nonnull(soup_message_headers_get_one(h, "Content-Security-Policy"));
        g_free(etag);
        etag = g_strdup(soup_message_headers_get_one(h, "ETag"));
        g_assert_nonnull(etag);
        g_bytes_unref(r.body);
        g_object_unref(r.msg);
    }
    soup_server_disconnect(server);
    while (g_main_context_pending(NULL))
        g_main_context_iteration(NULL, FALSE);
    g_slist_free_full(uris, (GDestroyNotify)g_uri_unref);
}

void test_rest_middleware_register(void) {
    g_test_add_func("/middleware/send_json_304_keeps_security_headers", test_send_json_304_keeps_security_headers);
    g_test_add_func("/middleware/send_json_etag_only_for_get_200", test_send_json_etag_only_for_get_200);
    g_test_add_func("/middleware/error_response_has_security_headers", test_error_response_has_security_headers);
    g_test_add_func("/middleware/rate_limit_auth_strict", test_rate_limit_auth_strict);
    g_test_add_func("/middleware/rate_limit_metrics_loose", test_rate_limit_metrics_loose);
    g_test_add_func("/middleware/rate_limit_default", test_rate_limit_default);
    g_test_add_func("/middleware/rate_limit_null_safe", test_rate_limit_null_safe);
    g_test_add_func("/middleware/rate_limit_bucket_is_endpoint_scoped", test_rate_limit_bucket_is_endpoint_scoped);
    g_test_add_func("/middleware/forwarded_clients_have_distinct_rate_buckets", test_forwarded_clients_have_distinct_rate_buckets);
    g_test_add_func("/middleware/rpc_timeout_default", test_rpc_timeout_default);
    g_test_add_func("/middleware/rpc_timeout_long_running", test_rpc_timeout_long_running);
    g_test_add_func("/middleware/rpc_timeout_hostkey_scan", test_rpc_timeout_hostkey_scan);
    g_test_add_func("/middleware/rpc_timeout_dlq_retry", test_rpc_timeout_dlq_retry);
    g_test_add_func("/middleware/rpc_timeout_guest_exec", test_rpc_timeout_guest_exec);
    g_test_add_func("/middleware/rpc_timeout_null_safe", test_rpc_timeout_null_safe);
    g_test_add_func("/middleware/etag_compute_basic", test_etag_compute_basic);
    g_test_add_func("/middleware/etag_deterministic", test_etag_deterministic);
    g_test_add_func("/middleware/etag_different_for_different_body", test_etag_different_for_different_body);
    g_test_add_func("/middleware/etag_empty_body", test_etag_empty_body);
}
