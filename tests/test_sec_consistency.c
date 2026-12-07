                                                                                                             
                                                                                                      
                                                               
                                                                       
                                              
   
                               
                                                                                                        
  
                                        
                                                
   
#include <glib.h>
#include <glib/gstdio.h>
#include <json-glib/json-glib.h>
#include <sqlite3.h>
#include <string.h>

#include "modules/auth/pcv_rbac.h"
#include "api/rest_server.h"
#include "api/rest_internal.h"
#include <libsoup/soup.h>
#include "modules/dispatcher/dispatcher_shared.h"
#include "modules/dispatcher/handler_auth.h"
#include "modules/dispatcher/rpc_completion.h"
#include "utils/pcv_config.h"
#include "utils/pcv_jwt.h"
#include "utils/pcv_ssrf.h"

                            
void pcv_test_audit_reset(void);
gint pcv_test_audit_call_count(void);
const gchar *pcv_test_audit_username_at(gint row);
const gchar *pcv_test_audit_method_at(gint row);
const gchar *pcv_test_audit_target_at(gint row);
const gchar *pcv_test_audit_result_at(gint row);
const gchar *pcv_test_audit_source_at(gint row);
const gchar *pcv_test_last_uds_response(void);
const gchar *pcv_test_vnc_closes(void);
void pcv_test_vnc_closes_reset(void (*observer)(void));

static gchar *g_dir;
static gchar *g_db;

static void
sc_setup(void)
{
    g_dir = g_dir_make_tmp("pcv-sec-consistency-XXXXXX", NULL);
    g_assert_nonnull(g_dir);
    g_db = g_build_filename(g_dir, "rbac.db", NULL);
    pcv_jwt_init("sec-consistency-test-secret-32-bytes!");
    pcv_rbac_init(g_db);
    pcv_test_audit_reset();
}

static void
sc_teardown(void)
{
    pcv_rbac_shutdown();
    pcv_jwt_shutdown();
    gchar *wal = g_strconcat(g_db, "-wal", NULL), *shm = g_strconcat(g_db, "-shm", NULL);
    g_unlink(g_db); g_unlink(wal); g_unlink(shm);
    g_free(wal); g_free(shm);
    g_rmdir(g_dir);
    g_clear_pointer(&g_db, g_free);
    g_clear_pointer(&g_dir, g_free);
}

                                           
static void
raw_exec(const gchar *sql)
{
    sqlite3 *db = NULL;
    g_assert_cmpint(sqlite3_open(g_db, &db), ==, SQLITE_OK);
    char *err = NULL;
    int rc = sqlite3_exec(db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) g_error("raw_exec failed: %s", err ? err : "?");
    sqlite3_close(db);
}

                                                             
static gchar *
raw_text(const gchar *sql)
{
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    g_assert_cmpint(sqlite3_open(g_db, &db), ==, SQLITE_OK);
    g_assert_cmpint(sqlite3_prepare_v2(db, sql, -1, &st, NULL), ==, SQLITE_OK);
    gchar *out = NULL;
    if (sqlite3_step(st) == SQLITE_ROW && sqlite3_column_text(st, 0))
        out = g_strdup((const gchar *)sqlite3_column_text(st, 0));
    sqlite3_finalize(st);
    sqlite3_close(db);
    return out;
}

                                                                      

                                      
static gchar *
issue_key(const gchar *client)
{
    gchar *key = NULL;
    GError *err = NULL;
    g_assert_true(pcv_rbac_apikey_create(client, PCV_ROLE_OPERATOR, NULL, 0, &key, &err));
    g_assert_no_error(err);
    return key;
}

                             
static void
verify_ok(const gchar *key)
{
    PcvRole role = PCV_ROLE_VIEWER;
    GError *err = NULL;
    g_autofree gchar *client = pcv_rbac_verify_api_key(key, &role, &err);
    g_assert_no_error(err);
    g_assert_nonnull(client);
    g_assert_cmpint(role, ==, PCV_ROLE_OPERATOR);
}

                                                                                                   
static void
test_d1_verify_writes_last_used(void)
{
    sc_setup();
    g_autofree gchar *key = issue_key("ci-bot");
    g_autofree gchar *before = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    g_assert_null(before);
    verify_ok(key);
    g_autofree gchar *after = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    g_assert_nonnull(after);
    sc_teardown();
}

                                                      
static void
test_d1_last_used_throttled_60s(void)
{
    sc_setup();
    g_autofree gchar *key = issue_key("ci-bot");
    verify_ok(key);

                           
    raw_exec("UPDATE api_keys SET last_used_at=datetime('now','-30 seconds') WHERE client_name='ci-bot'");
    g_autofree gchar *in_window = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    verify_ok(key);
    g_autofree gchar *still = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    g_assert_cmpstr(still, ==, in_window);

                            
    raw_exec("UPDATE api_keys SET last_used_at=datetime('now','-61 seconds') WHERE client_name='ci-bot'");
    g_autofree gchar *stale = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    verify_ok(key);
    g_autofree gchar *fresh = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    g_assert_cmpstr(fresh, !=, stale);
    g_autofree gchar *recent = raw_text(
        "SELECT 1 FROM api_keys WHERE client_name='ci-bot' AND last_used_at >= datetime('now','-5 seconds')");
    g_assert_nonnull(recent);

                                                 
    raw_exec("UPDATE api_keys SET last_used_at=datetime('now','+1 day') WHERE client_name='ci-bot'");
    verify_ok(key);
    g_autofree gchar *not_future = raw_text(
        "SELECT 1 FROM api_keys WHERE client_name='ci-bot' AND last_used_at <= datetime('now')");
    g_assert_nonnull(not_future);
    sc_teardown();
}

                                                    
static void
test_d1_failed_auth_writes_nothing(void)
{
    sc_setup();
    g_autofree gchar *key = issue_key("ci-bot");

    g_autofree gchar *bogus = g_strdup(key);
    bogus[10] = (bogus[10] == 'a') ? 'b' : 'a';
    GError *err = NULL;
    g_assert_null(pcv_rbac_verify_api_key(bogus, NULL, &err));
    g_clear_error(&err);
    g_autofree gchar *after_bogus = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    g_assert_null(after_bogus);

    g_assert_true(pcv_rbac_apikey_revoke("ci-bot", &err));
    g_assert_no_error(err);
    g_assert_null(pcv_rbac_verify_api_key(key, NULL, &err));
    g_clear_error(&err);
    g_autofree gchar *after_revoked = raw_text("SELECT last_used_at FROM api_keys WHERE client_name='ci-bot'");
    g_assert_null(after_revoked);
    sc_teardown();
}

                                                              

                                                        
static void
scope_begin(const gchar *method, const gchar *actor)
{
    pcv_rpc_completion_begin(method);
    pcv_rpc_completion_set_actor(actor);
    pcv_test_audit_reset();
}

static void
scope_end(void)
{
    (void)pcv_rpc_completion_finish();
}

                                                 
static void
assert_one_row(const gchar *actor, const gchar *method, const gchar *target, const gchar *result)
{
    if (pcv_test_audit_call_count() != 1)
        g_error("감사 행 %d개(기대 1): 0행 %s/%s", pcv_test_audit_call_count(),
                pcv_test_audit_method_at(0) ? pcv_test_audit_method_at(0) : "-",
                pcv_test_audit_method_at(1) ? pcv_test_audit_method_at(1) : "-");
    g_assert_cmpstr(pcv_test_audit_username_at(0), ==, actor);
    g_assert_cmpstr(pcv_test_audit_method_at(0), ==, method);
    g_assert_cmpstr(pcv_test_audit_target_at(0), ==, target);
    g_assert_cmpstr(pcv_test_audit_result_at(0), ==, result);
}

static void
call_create(const gchar *actor, const gchar *username)
{
    JsonObject *p = json_object_new();
    json_object_set_string_member(p, "username", username);
    json_object_set_string_member(p, "password", "Sec-Consistency-Pw-73!");
    json_object_set_string_member(p, "role", "viewer");
    scope_begin("auth.user.create", actor);
    handle_auth_user_create(p, "1", NULL, NULL);
    json_object_unref(p);
}

static void
call_delete(const gchar *actor, const gchar *username)
{
    JsonObject *p = json_object_new();
    json_object_set_string_member(p, "username", username);
    scope_begin("auth.user.delete", actor);
    handle_auth_user_delete(p, "1", NULL, NULL);
    json_object_unref(p);
}

                                                                                 
static void
call_role_set(const gchar *actor, const gchar *caller_sub, const gchar *username, const gchar *role)
{
    JsonObject *p = json_object_new();
    json_object_set_string_member(p, "username", username);
    json_object_set_string_member(p, "role", role);
    if (caller_sub)
        json_object_set_string_member(p, "_pcv_caller_sub", caller_sub);
    scope_begin("auth.role.set", actor);
    handle_auth_role_set(p, "1", NULL, NULL);
    json_object_unref(p);
}

                                               
static void
test_d2_user_create_one_row(void)
{
    sc_setup();
    call_create("alice", "bob");
    assert_one_row("alice", "auth.user.create", "bob", "ok");
    scope_end();

    call_create("alice", "bob");
    assert_one_row("alice", "auth.user.create", "bob", "fail");
    scope_end();
    sc_teardown();
}

                               
static void
test_d2_user_delete_one_row(void)
{
    sc_setup();
    call_create("alice", "bob");
    scope_end();

    call_delete("alice", "bob");
    assert_one_row("alice", "auth.user.delete", "bob", "ok");
    scope_end();

    call_delete("alice", "bob");
    assert_one_row("alice", "auth.user.delete", "bob", "fail");
    scope_end();
    sc_teardown();
}

                                                              
static void
test_d2_role_set_one_row_keeps_before_after(void)
{
    sc_setup();
    call_create("alice", "bob");
    scope_end();

    call_role_set("alice", "alice", "bob", "operator");
    assert_one_row("alice", "auth.role.set", "bob", "ok");
    g_assert_cmpstr(pcv_test_audit_source_at(0), ==, "viewer->operator");
    scope_end();

    call_role_set("alice", "alice", "bob", "admin");
    assert_one_row("alice", "auth.role.set", "bob", "ok");
    g_assert_cmpstr(pcv_test_audit_source_at(0), ==, "operator->admin");
    scope_end();

    call_role_set("alice", "alice", "nobody", "admin");
    assert_one_row("alice", "auth.role.set", "nobody", "fail");
    scope_end();
    sc_teardown();
}

                                                                    
                                                                
static void
test_d2_role_set_self_denied_one_row(void)
{
    sc_setup();
    call_create("alice", "bob");
    scope_end();

    call_role_set("bob", "bob", "bob", "admin");
    assert_one_row("bob", "auth.role.set", "bob", "denied");
    scope_end();
    g_assert_nonnull(strstr(pcv_test_last_uds_response(), "Self role change"));
    g_autofree gchar *role = raw_text("SELECT role FROM users WHERE username='bob'");
    g_assert_cmpstr(role, ==, "0");                   

                                                 
    call_role_set("local-admin", NULL, "bob", "operator");
    assert_one_row("local-admin", "auth.role.set", "bob", "ok");
    scope_end();
    sc_teardown();
}

                                                                         
                                
static gchar *g_seen_at_close;
static void see_bob_role(void)
{ g_free(g_seen_at_close); g_seen_at_close = raw_text("SELECT role FROM users WHERE username='bob'"); }
static void see_jti_revoked(void)
{ g_free(g_seen_at_close); g_seen_at_close = g_strdup(pcv_jwt_blacklist_check("0123456789abcdef") ? "revoked" : "live"); }
static void see_bob_live_sessions(void)
{ g_free(g_seen_at_close); g_seen_at_close = raw_text("SELECT COUNT(*) FROM sessions WHERE username='bob' AND revoked=0"); }

static void
test_m1_role_set_closes_vnc_after_commit(void)
{
    sc_setup();
    call_create("alice", "bob");
    scope_end();
    pcv_test_vnc_closes_reset(see_bob_role);
    call_role_set("alice", "alice", "bob", "operator");
    scope_end();
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "above:bob:1;");
    g_assert_cmpstr(g_seen_at_close, ==, "1");

    pcv_test_vnc_closes_reset(NULL);
    call_role_set("alice", "alice", "nobody", "viewer");
    scope_end();
    call_role_set("bob", "bob", "bob", "viewer");
    scope_end();
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "");
    g_clear_pointer(&g_seen_at_close, g_free);
    sc_teardown();
}

static void
test_m1_session_revoke_closes_that_token_after_blacklist(void)
{
    sc_setup();
    JsonObject *p = json_object_new();
    json_object_set_string_member(p, "jti", "0123456789abcdef");
    pcv_test_vnc_closes_reset(see_jti_revoked);
    scope_begin("auth.session.revoke", "alice");
    handle_session_revoke(p, "1", NULL, NULL);
    scope_end();
    json_object_unref(p);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "token:0123456789abcdef;");
    g_assert_cmpstr(g_seen_at_close, ==, "revoked");
    pcv_test_vnc_closes_reset(NULL);
    g_clear_pointer(&g_seen_at_close, g_free);
    sc_teardown();
}

static void
test_m1_user_sessions_revoke_closes_after_store(void)
{
    sc_setup();
    call_create("alice", "bob");
    scope_end();
    g_autofree gchar *refresh = NULL;
    g_autofree gchar *access = pcv_rbac_authenticate_v2("bob", "Sec-Consistency-Pw-73!", &refresh, NULL);
    g_assert_nonnull(access);
    JsonObject *p = json_object_new();
    json_object_set_string_member(p, "username", "bob");
    pcv_test_vnc_closes_reset(see_bob_live_sessions);
    scope_begin("auth.user.sessions.revoke", "alice");
    handle_user_sessions_revoke(p, "1", NULL, NULL);
    scope_end();
    json_object_unref(p);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "sessions:bob;");
    g_assert_cmpstr(g_seen_at_close, ==, "0");
    pcv_test_vnc_closes_reset(NULL);
    g_clear_pointer(&g_seen_at_close, g_free);
    sc_teardown();
}

static gchar *g_rest_jti;
static GString *g_rest_seen;
static void rest_see_state(void)
{
    g_autofree gchar *live = raw_text("SELECT COUNT(*) FROM sessions WHERE username='bob' AND revoked=0");
    g_string_append_printf(g_rest_seen, "%s:%s;", live, pcv_jwt_blacklist_check(g_rest_jti) ? "revoked" : "live");
}
static void
rest_serve(SoupServer *server, SoupServerMessage *msg, const char *path, GHashTable *query, gpointer data)
{
    (void)server; (void)query; (void)data;
    PcvRestRequest rq = { .msg = msg, .path = path, .method = soup_server_message_get_method(msg), .request_client_ip = "192.0.2.10" };
    PcvRestStep step = pcv_rest_auth_logout(&rq);
    if (step == PCV_REST_STEP_NEXT) step = pcv_rest_auth_password(&rq);
    g_assert_cmpint(step, ==, PCV_REST_STEP_CLEANUP);
}
typedef struct { GBytes *reply; gboolean done; } RestReply;
static void rest_done(GObject *session, GAsyncResult *result, gpointer data)
{
    RestReply *reply = data; GError *error = NULL;
    reply->reply = soup_session_send_and_read_finish(SOUP_SESSION(session), result, &error);
    g_assert_no_error(error);
    reply->done = TRUE;
}
static gboolean rest_wake(gpointer data) { (void)data; return G_SOURCE_CONTINUE; }
static guint
rest_post(const gchar *path, const gchar *access, const gchar *body)
{
    GMainContext *context = g_main_context_new();
    g_main_context_push_thread_default(context);
    SoupServer *server = soup_server_new(NULL, NULL);
    soup_server_add_handler(server, NULL, rest_serve, NULL, NULL);
    g_assert_true(soup_server_listen_local(server, 0, SOUP_SERVER_LISTEN_IPV4_ONLY, NULL));
    GSList *uris = soup_server_get_uris(server);
    g_autofree gchar *url = g_strdup_printf("http://127.0.0.1:%d%s", g_uri_get_port(uris->data), path);
    g_slist_free_full(uris, (GDestroyNotify)g_uri_unref);
    SoupSession *session = soup_session_new();
    g_object_set(session, "proxy-resolver", NULL, NULL);
    SoupMessage *msg = soup_message_new("POST", url);
    if (access) {
        g_autofree gchar *bearer = g_strdup_printf("Bearer %s", access);
        soup_message_headers_append(soup_message_get_request_headers(msg), "Authorization", bearer);
    }
    g_autoptr(GBytes) bytes = g_bytes_new(body, strlen(body));
    soup_message_set_request_body_from_bytes(msg, "application/json", bytes);
    RestReply reply = {0};
    soup_session_send_and_read_async(session, msg, G_PRIORITY_DEFAULT, NULL, rest_done, &reply);

    GSource *wake = g_timeout_source_new_seconds(1);
    g_source_set_callback(wake, rest_wake, NULL, NULL);
    g_source_attach(wake, context);
    gint64 until = g_get_monotonic_time() + 180 * G_USEC_PER_SEC;
    while (!reply.done && g_get_monotonic_time() < until) g_main_context_iteration(context, TRUE);
    g_source_destroy(wake); g_source_unref(wake);
    g_assert_true(reply.done);
    guint status = soup_message_get_status(msg);
    g_clear_pointer(&reply.reply, g_bytes_unref);
    g_object_unref(msg); soup_session_abort(session); g_object_unref(session);
    soup_server_disconnect(server); g_object_unref(server);
    while (g_main_context_iteration(context, FALSE)) { }
    g_main_context_pop_thread_default(context); g_main_context_unref(context);
    return status;
}

static void
rest_login_bob(gchar **access, gchar **refresh)
{
    call_create("alice", "bob");
    scope_end();
    *access = pcv_rbac_authenticate_v2("bob", "Sec-Consistency-Pw-73!", refresh, NULL);
    g_assert_nonnull(*access);
    g_free(g_rest_jti); g_rest_jti = pcv_jwt_token_id(*access);
    g_assert_nonnull(g_rest_jti);
    if (!g_rest_seen) g_rest_seen = g_string_new(NULL);
    g_string_truncate(g_rest_seen, 0);
    pcv_test_vnc_closes_reset(rest_see_state);
}
static void
rest_finish(void)
{
    pcv_test_vnc_closes_reset(NULL);
    g_clear_pointer(&g_rest_jti, g_free);
    sc_teardown();
}

static void
test_m1_rest_logout_closes_that_token(void)
{
    sc_setup();
    g_autofree gchar *access = NULL, *refresh = NULL;
    rest_login_bob(&access, &refresh);
    g_autofree gchar *body = g_strdup_printf("{\"refresh_token\":\"%s\"}", refresh);
    g_assert_cmpuint(rest_post("/api/v1/auth/logout", access, body), ==, 200);
    g_autofree gchar *expected = g_strdup_printf("token:%s;", g_rest_jti);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, expected);
    g_assert_cmpstr(g_rest_seen->str, ==, "0:revoked;");
    rest_finish();
}

static void
test_m1_rest_logout_all_closes_that_user(void)
{
    sc_setup();
    g_autofree gchar *access = NULL, *refresh = NULL;
    rest_login_bob(&access, &refresh);
    g_assert_cmpuint(rest_post("/api/v1/auth/logout/all", access, "{}"), ==, 200);
    g_autofree gchar *expected = g_strdup_printf("sessions:bob;token:%s;", g_rest_jti);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, expected);
    g_assert_cmpstr(g_rest_seen->str, ==, "0:live;0:revoked;");
    rest_finish();
}
static void
test_m1_rest_logout_all_by_refresh_only_closes_that_user(void)
{
    sc_setup();
    g_autofree gchar *access = NULL, *refresh = NULL;
    rest_login_bob(&access, &refresh);

    g_autofree gchar *other_refresh = NULL;
    g_autofree gchar *other_access = pcv_rbac_authenticate_v2("bob", "Sec-Consistency-Pw-73!", &other_refresh, NULL);
    g_assert_nonnull(other_access);
    g_autofree gchar *body = g_strdup_printf("{\"refresh_token\":\"%s\"}", refresh);
    g_assert_cmpuint(rest_post("/api/v1/auth/logout/all", NULL, body), ==, 200);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "sessions:bob;");
    g_assert_cmpstr(g_rest_seen->str, ==, "0:live;");
    rest_finish();
}

static void
test_m1_rest_logout_without_access_closes_nothing(void)
{
    sc_setup();
    g_autofree gchar *access = NULL, *refresh = NULL;
    rest_login_bob(&access, &refresh);
    g_autofree gchar *body = g_strdup_printf("{\"refresh_token\":\"%s\"}", refresh);
    g_assert_cmpuint(rest_post("/api/v1/auth/logout", NULL, body), ==, 200);
    g_assert_cmpuint(rest_post("/api/v1/auth/logout/all", NULL, "{}"), ==, 401);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "");
    rest_finish();
}

static void
test_m1_rest_password_change_closes_that_user_after_commit(void)
{
    sc_setup();
    g_autofree gchar *access = NULL, *refresh = NULL;
    rest_login_bob(&access, &refresh);
    g_assert_cmpuint(rest_post("/api/v1/auth/password", access,
        "{\"old_password\":\"Wrong-Password-11!\",\"new_password\":\"Sec-Consistency-Pw-91!\"}"), ==, 401);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "");
    g_assert_cmpuint(rest_post("/api/v1/auth/password", access,
        "{\"old_password\":\"Sec-Consistency-Pw-73!\",\"new_password\":\"Sec-Consistency-Pw-91!\"}"), ==, 200);
    g_assert_cmpstr(pcv_test_vnc_closes(), ==, "sessions:bob;");
    g_assert_cmpstr(g_rest_seen->str, ==, "0:live;");
    rest_finish();
}

static void
test_d2_rbac_layer_writes_no_audit_row(void)
{
    sc_setup();
    GError *err = NULL;
    pcv_test_audit_reset();
    g_assert_true(pcv_rbac_user_create("carol", "pw", PCV_ROLE_VIEWER, NULL, &err));
    g_assert_no_error(err);
    g_assert_false(pcv_rbac_user_create("carol", "pw", PCV_ROLE_VIEWER, NULL, &err));
    g_clear_error(&err);
    g_assert_true(pcv_rbac_user_set_role("carol", PCV_ROLE_OPERATOR, NULL, &err));
    g_assert_no_error(err);
    g_assert_true(pcv_rbac_user_delete("carol", &err));
    g_assert_no_error(err);
    g_assert_cmpint(pcv_test_audit_call_count(), ==, 0);
    sc_teardown();
}

                                                                       
static void
test_d2_bootstrap_admin_audit_kept(void)
{
    g_autofree gchar *dir = g_dir_make_tmp("pcv-sec-consistency-boot-XXXXXX", NULL);
    g_autofree gchar *conf = g_build_filename(dir, "daemon.conf", NULL);
    g_assert_true(g_file_set_contents(conf,
        "[daemon]\nadmin_user=bootadmin\nadmin_password=Sec-Consistency-Boot-73!\n", -1, NULL));
    g_autofree gchar *saved = g_strdup(g_getenv("PCV_CONFIG_PATH"));
    g_setenv("PCV_CONFIG_PATH", conf, TRUE);
    pcv_config_init();

    g_dir = g_strdup(dir);
    g_db = g_build_filename(g_dir, "rbac.db", NULL);
    pcv_jwt_init("sec-consistency-test-secret-32-bytes!");
    pcv_test_audit_reset();
    pcv_rbac_init(g_db);                               
    g_assert_cmpint(pcv_test_audit_call_count(), ==, 1);
    g_assert_cmpstr(pcv_test_audit_method_at(0), ==, "auth.user.create");
    g_assert_cmpstr(pcv_test_audit_target_at(0), ==, "bootadmin");
    g_assert_cmpstr(pcv_test_audit_result_at(0), ==, "ok");
    g_assert_cmpstr(pcv_test_audit_source_at(0), ==, "bootstrap");

                                          
    pcv_rbac_shutdown();
    pcv_test_audit_reset();
    pcv_rbac_init(g_db);
    g_assert_cmpint(pcv_test_audit_call_count(), ==, 0);

    pcv_config_shutdown();
                                                                                       
    g_setenv("PCV_CONFIG_PATH", saved ? saved : "/nonexistent/pcv-test-isolated.conf", TRUE);
    pcv_config_init();
    g_unlink(conf);
    sc_teardown();
}

                                                   
static void
test_d2_rest_gate_denial_method_set(void)
{
    g_assert_true(pcv_rest_method_is_user_admin("auth.user.create"));
    g_assert_true(pcv_rest_method_is_user_admin("auth.user.delete"));
    g_assert_true(pcv_rest_method_is_user_admin("auth.role.set"));
    g_assert_false(pcv_rest_method_is_user_admin("auth.user.list"));
    g_assert_false(pcv_rest_method_is_user_admin("vm.list"));
    g_assert_false(pcv_rest_method_is_user_admin(NULL));
}

                                                              

                                                                                   
                                                                
static void
test_d3_invalid_refresh_actor_is_dash(void)
{
    sc_setup();
    pcv_test_audit_reset();
    GError *err = NULL;
    g_autofree gchar *access = pcv_rbac_refresh_token("not-a-real-refresh-token", NULL, &err);
    g_assert_null(access);
    g_clear_error(&err);
    assert_one_row("-", "auth.token.refresh", "unknown", "invalid token");

                                                    
    scope_begin("auth.token.refresh", "someone");
    g_autofree gchar *again = pcv_rbac_refresh_token("not-a-real-refresh-token", NULL, &err);
    g_assert_null(again);
    g_clear_error(&err);
    assert_one_row("-", "auth.token.refresh", "unknown", "invalid token");
    scope_end();
    sc_teardown();
}

                                                                   

                                                           
static void
test_d8_redact_origin(void)
{
    static const struct { const gchar *in; const gchar *out; } cases[] = {
        { "https://hooks.slack.com/services/T000/B000/XXXX", "https://hooks.slack.com" },
        { "https://api.telegram.org/bot123:ABC/sendMessage", "https://api.telegram.org" },
        { "http://user:pw@alerts.example.com:8443/hook?k=v#f", "http://alerts.example.com" },
        { "https://[2001:db8::1]:8443/hook", "https://[2001:db8::1]" },
        { "", "" },
        { "not a url /with/SECRET", "(invalid-url)" },
        { "https:///no-host/SECRET", "(invalid-url)" },
                                               
        { "https://user:p@ss@host.example/p", "(invalid-url)" },
        { "https://host\\secret/path", "(invalid-url)" },
        { "https://SECRET%2Fhost.example/x", "(invalid-url)" },
        { "https://host%20secret.example/", "(invalid-url)" },
        { "https://a%3Asecret/x", "(invalid-url)" },
        { "https://host%25secret/x", "(invalid-url)" },
                         
        { "https://user:p%40ss@host.example/", "https://host.example" },
        { "https://[2001:db8::1]/", "https://[2001:db8::1]" },
        { "https://[fe80::1%25eth0]:8443/hook", "https://[fe80::1%eth0]" },
        { "https://my_host-1.example:8443/hook", "https://my_host-1.example" },
        { "https://host.example?token=SECRET", "https://host.example" },
        { "https://host.example#token=SECRET", "https://host.example" },
        { "http://192.0.2.1:9/SECRET", "http://192.0.2.1" },
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree gchar *got = pcv_url_redact_origin(cases[i].in);
        g_assert_cmpstr(got, ==, cases[i].out);
    }
    g_autofree gchar *none = pcv_url_redact_origin(NULL);
    g_assert_cmpstr(none, ==, "");
}

                                                                                       
                                                 
static void
test_d8_member_for_caller(void)
{
    static const gchar *const url = "https://hooks.slack.com/services/T000/B000/XXXX";
    static const struct { gboolean inject; gint role; const gchar *expect; } cases[] = {
        { FALSE, 0, "https://hooks.slack.com/services/T000/B000/XXXX" },               
        { TRUE, PCV_ROLE_ADMIN, "https://hooks.slack.com/services/T000/B000/XXXX" },
        { TRUE, PCV_ROLE_OPERATOR, "https://hooks.slack.com" },
        { TRUE, PCV_ROLE_VIEWER, "https://hooks.slack.com" },
        { TRUE, 99, "https://hooks.slack.com" },
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); i++) {
        JsonObject *params = json_object_new();
        if (cases[i].inject)
            json_object_set_int_member(params, "_pcv_caller_role", cases[i].role);
        JsonObject *cfg = json_object_new();
        json_object_set_string_member(cfg, "webhook_url", url);
        json_object_set_int_member(cfg, "cpu_warn", 80);
        pcv_disp_webhook_member_for_caller(cfg, "webhook_url", params, NULL);
        pcv_disp_webhook_member_for_caller(cfg, "webhook_crit_url", params, NULL);              
        pcv_disp_webhook_member_for_caller(cfg, "cpu_warn", params, NULL);                       
        g_assert_cmpstr(json_object_get_string_member(cfg, "webhook_url"), ==, cases[i].expect);
        g_assert_false(json_object_has_member(cfg, "webhook_crit_url"));
        g_assert_cmpint(json_object_get_int_member(cfg, "cpu_warn"), ==, 80);
        json_object_unref(cfg);
        json_object_unref(params);
    }
}

void
test_sec_consistency_register(void)
{
    g_test_add_func("/sec_consistency/d1/verify_writes_last_used", test_d1_verify_writes_last_used);
    g_test_add_func("/sec_consistency/d1/last_used_throttled_60s", test_d1_last_used_throttled_60s);
    g_test_add_func("/sec_consistency/d1/failed_auth_writes_nothing", test_d1_failed_auth_writes_nothing);
    g_test_add_func("/sec_consistency/d2/user_create_one_row", test_d2_user_create_one_row);
    g_test_add_func("/sec_consistency/d2/user_delete_one_row", test_d2_user_delete_one_row);
    g_test_add_func("/sec_consistency/d2/role_set_one_row_keeps_before_after",
                    test_d2_role_set_one_row_keeps_before_after);
    g_test_add_func("/sec_consistency/d2/role_set_self_denied_one_row", test_d2_role_set_self_denied_one_row);
    g_test_add_func("/sec_consistency/d2/rbac_layer_writes_no_audit_row", test_d2_rbac_layer_writes_no_audit_row);
    g_test_add_func("/sec_consistency/d2/bootstrap_admin_audit_kept", test_d2_bootstrap_admin_audit_kept);
    g_test_add_func("/sec_consistency/d2/rest_gate_denial_method_set", test_d2_rest_gate_denial_method_set);
    g_test_add_func("/sec_consistency/d3/invalid_refresh_actor_is_dash", test_d3_invalid_refresh_actor_is_dash);
    g_test_add_func("/sec_consistency/d8/redact_origin", test_d8_redact_origin);
    g_test_add_func("/sec_consistency/m1/role_set_closes_vnc_after_commit", test_m1_role_set_closes_vnc_after_commit);
    g_test_add_func("/sec_consistency/m1/session_revoke_closes_token", test_m1_session_revoke_closes_that_token_after_blacklist);
    g_test_add_func("/sec_consistency/m1/user_sessions_revoke_closes_console", test_m1_user_sessions_revoke_closes_after_store);
    g_test_add_func("/sec_consistency/m1/rest_logout_closes_token", test_m1_rest_logout_closes_that_token);
    g_test_add_func("/sec_consistency/m1/rest_logout_all_closes_user", test_m1_rest_logout_all_closes_that_user);
    g_test_add_func("/sec_consistency/m1/rest_logout_all_refresh_only", test_m1_rest_logout_all_by_refresh_only_closes_that_user);
    g_test_add_func("/sec_consistency/m1/rest_logout_without_access", test_m1_rest_logout_without_access_closes_nothing);
    g_test_add_func("/sec_consistency/m1/rest_password_change_closes_user", test_m1_rest_password_change_closes_that_user_after_commit);
    g_test_add_func("/sec_consistency/d8/member_for_caller", test_d8_member_for_caller);
}
