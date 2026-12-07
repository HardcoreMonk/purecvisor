   
                                
                                                                                           
  
                                                                                        
                                                                                    
                                                                 
                                                         
   
                                                                          
#include <glib.h>
#include <glib/gstdio.h>
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "modules/network/network_manager.h"
#include "../../utils/pcv_validate.h"
#include "bpf/pcv_shared_bridge.h"                                           
#include "modules/network/physical_bridge_state.h"

#define NET_LOG_DOM "network"

                                                                                        
                                     
gchar *_physical_state_path(const gchar *state_dir, const gchar *bridge_name)
{
    gchar *filename = g_strdup_printf("%s.json", bridge_name);
    gchar *path = g_build_filename(state_dir, filename, NULL);
    g_free(filename);
    return path;
}

                                                                        
                                                
                                                                        
                                                
gboolean
pcv_network_live_l3_mutation_allowed_at(const gchar *bridge_name,
                                        const gchar *state_dir,
                                        const gchar *sysfs_net_root,
                                        gchar **reason_out)
{
    g_return_val_if_fail(reason_out != NULL, FALSE);
    const gchar *desired_dir = state_dir ? state_dir : PCV_PHYSICAL_NETWORK_STATE_DIR;
    const gchar *sysroot = sysfs_net_root ? sysfs_net_root : "/sys/class/net";
    *reason_out = NULL;
    if (!pcv_validate_bridge_name(bridge_name)) {
        *reason_out = g_strdup("invalid bridge name for live L3 mutation");
        return FALSE;
    }

    gchar *state_path = _physical_state_path(desired_dir, bridge_name);
    GStatBuf state_stat = {0};
    if (g_lstat(state_path, &state_stat) == 0) {
        *reason_out = g_strdup(
            "physical bridge live L3 mutation is disabled; delete and recreate safely");
        g_free(state_path);
        return FALSE;
    }
    gint state_errno = errno;
    g_free(state_path);
    if (state_errno != ENOENT) {
        *reason_out = g_strdup_printf(
            "cannot inspect physical bridge desired state: %s",
            g_strerror(state_errno));
        return FALSE;
    }

    gchar *bridge_kind = g_build_filename(sysroot, bridge_name, "bridge", NULL);
    GStatBuf bridge_stat = {0};
    if (g_lstat(bridge_kind, &bridge_stat) != 0) {
        gint saved_errno = errno;
        *reason_out = saved_errno == ENOENT
            ? g_strdup("network bridge does not exist")
            : g_strdup_printf("cannot inspect network bridge: %s",
                              g_strerror(saved_errno));
        g_free(bridge_kind);
        return FALSE;
    }
    if (!S_ISDIR(bridge_stat.st_mode)) {
        *reason_out = g_strdup("target is not a Linux bridge");
        g_free(bridge_kind);
        return FALSE;
    }
    g_free(bridge_kind);

    gchar *host_uplink = NULL;
    GError *uplink_error = NULL;
    if (!pcv_network_bridge_has_host_uplink_at(
            bridge_name, sysfs_net_root, &host_uplink, &uplink_error)) {
        *reason_out = g_strdup(uplink_error ? uplink_error->message
                                            : "cannot inspect bridge uplinks");
        g_clear_error(&uplink_error);
        return FALSE;
    }
    if (host_uplink) {
        *reason_out = g_strdup_printf(
            "bridge has host uplink '%s'; live L3 mutation is disabled",
            host_uplink);
        g_free(host_uplink);
        return FALSE;
    }
    return TRUE;
}

                                                                            
                                
void _physical_state_clear(PcvPhysicalBridgeState *state)
{
    if (!state) return;
    g_clear_pointer(&state->bridge_name, g_free);
    g_clear_pointer(&state->physical_if, g_free);
    g_clear_pointer(&state->uplink_mode, g_free);
    g_clear_pointer(&state->phase, g_free);
    g_clear_pointer(&state->physical_mac, g_free);
    g_clear_pointer(&state->portal_bridge_if, g_free);
    g_clear_pointer(&state->portal_if, g_free);
    g_clear_pointer(&state->bpf_sha256, g_free);
    state->mtu = 0;
    state->physical_was_up = FALSE;
    state->promisc_was_on = FALSE;
    state->generation = 0;
}

                                                                                      
                                            
                                                     
                                              
gboolean
_physical_state_save_full_at(const gchar *state_dir,
                             const PcvPhysicalBridgeState *state,
                             GError **error)
{
    if (!state_dir || !*state_dir || !state
        || !pcv_validate_bridge_name(state->bridge_name)
        || !pcv_validate_iface_name(state->physical_if)
        || (g_strcmp0(state->uplink_mode, "dedicated") != 0
            && g_strcmp0(state->uplink_mode, "shared") != 0)
        || !state->phase || !*state->phase) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                    "invalid physical bridge desired-state parameters");
        return FALSE;
    }
                                                                            
    if (g_mkdir_with_parents(state_dir, 0700) != 0 || chmod(state_dir, 0700) != 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "cannot prepare physical network state directory '%s': %s",
                    state_dir, g_strerror(errno));
        return FALSE;
    }

                                                                          
                            
    JsonBuilder *builder = json_builder_new();
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "schema_version");
    json_builder_add_int_value(builder, PCV_PHYSICAL_NETWORK_STATE_VERSION);
    json_builder_set_member_name(builder, "kind");
    json_builder_add_string_value(builder, "physical-bridge");
    json_builder_set_member_name(builder, "phase");
    json_builder_add_string_value(builder, state->phase);
    json_builder_set_member_name(builder, "bridge");
    json_builder_add_string_value(builder, state->bridge_name);
    json_builder_set_member_name(builder, "mode");
    json_builder_add_string_value(builder, "bridge");
    json_builder_set_member_name(builder, "uplink_mode");
    json_builder_add_string_value(builder, state->uplink_mode);
    json_builder_set_member_name(builder, "physical_if");
    json_builder_add_string_value(builder, state->physical_if);
    json_builder_set_member_name(builder, "physical_mac");
    json_builder_add_string_value(builder, state->physical_mac ? state->physical_mac : "");
    json_builder_set_member_name(builder, "mtu");
    json_builder_add_int_value(builder, state->mtu > 0 ? state->mtu : 1500);
    json_builder_set_member_name(builder, "physical_was_up");
    json_builder_add_boolean_value(builder, state->physical_was_up);
    json_builder_set_member_name(builder, "promisc_was_on");
    json_builder_add_boolean_value(builder, state->promisc_was_on);
    json_builder_set_member_name(builder, "dataplane");
    json_builder_add_string_value(builder,
        g_strcmp0(state->uplink_mode, "shared") == 0 ? "tc-bpf-portal" : "linux-bridge-port");
    json_builder_set_member_name(builder, "bpf_revision");
    json_builder_add_int_value(builder,
        g_strcmp0(state->uplink_mode, "shared") == 0 ? PCV_SHARED_BPF_REVISION : 0);
    json_builder_set_member_name(builder, "bpf_sha256");
    json_builder_add_string_value(builder, state->bpf_sha256 ? state->bpf_sha256 : "");
    json_builder_set_member_name(builder, "generation");
    json_builder_add_int_value(builder, state->generation);
    json_builder_set_member_name(builder, "portal_bridge_if");
    json_builder_add_string_value(builder,
                                  state->portal_bridge_if ? state->portal_bridge_if : "");
    json_builder_set_member_name(builder, "portal_if");
    json_builder_add_string_value(builder, state->portal_if ? state->portal_if : "");
    json_builder_set_member_name(builder, "tc_priority");
    json_builder_add_int_value(builder, PCV_SHARED_TC_PRIORITY);
    json_builder_set_member_name(builder, "tc_handle_phys_ingress");
    json_builder_add_int_value(builder, PCV_SHARED_TC_HANDLE_PHYS_INGRESS);
    json_builder_set_member_name(builder, "tc_handle_phys_egress");
    json_builder_add_int_value(builder, PCV_SHARED_TC_HANDLE_PHYS_EGRESS);
    json_builder_set_member_name(builder, "tc_handle_portal");
    json_builder_add_int_value(builder, PCV_SHARED_TC_HANDLE_PORTAL);
    json_builder_end_object(builder);
    JsonNode *root = json_builder_get_root(builder);
    JsonGenerator *generator = json_generator_new();
    json_generator_set_root(generator, root);
    gsize data_len = 0;
    gchar *data = json_generator_to_data(generator, &data_len);

    gchar *target = _physical_state_path(state_dir, state->bridge_name);
    gchar *tmp_template = g_build_filename(state_dir, ".physical-bridge-XXXXXX", NULL);
    gint fd = g_mkstemp_full(tmp_template, O_RDWR | O_CLOEXEC, 0600);
    gboolean ok = FALSE;
    if (fd < 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "cannot create desired-state temporary file: %s", g_strerror(errno));
        goto out;
    }
    gsize written = 0;
    while (written < data_len) {
        ssize_t n = write(fd, data + written, data_len - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                        "cannot write physical bridge desired state: %s", g_strerror(errno));
            goto close_out;
        }
        written += (gsize)n;
    }
    if (fsync(fd) != 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "cannot sync physical bridge desired state: %s", g_strerror(errno));
        goto close_out;
    }
    if (close(fd) != 0) {
        fd = -1;
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "cannot close physical bridge desired state: %s", g_strerror(errno));
        goto out;
    }
    fd = -1;
                                                                
    if (g_rename(tmp_template, target) != 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                    "cannot commit physical bridge desired state: %s", g_strerror(errno));
        goto out;
    }
    gint dir_fd = open(state_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir_fd < 0 || fsync(dir_fd) != 0) {
        gint saved_errno = errno;
        if (dir_fd >= 0) close(dir_fd);
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(saved_errno),
                    "cannot sync physical network state directory: %s",
                    g_strerror(saved_errno));
        goto out;
    }
    close(dir_fd);
    ok = TRUE;
    goto out;

close_out:
    close(fd);
    fd = -1;
out:
    if (!ok) g_unlink(tmp_template);
    g_free(target);
    g_free(tmp_template);
    g_free(data);
    g_object_unref(generator);
    json_node_free(root);
    g_object_unref(builder);
    return ok;
}

                                                                                       
                                         
gboolean
pcv_network_physical_state_save_at(const gchar *state_dir,
                                   const gchar *bridge_name,
                                   const gchar *physical_if,
                                   gint mtu,
                                   gboolean physical_was_up,
                                   GError **error)
{
    PcvPhysicalBridgeState state = {
        .bridge_name = (gchar *)bridge_name,
        .physical_if = (gchar *)physical_if,
        .uplink_mode = "dedicated",
        .phase = "active",
        .mtu = mtu,
        .physical_was_up = physical_was_up,
    };
    return _physical_state_save_full_at(state_dir, &state, error);
}

                                                                                   
                                                                        
                                           
gboolean
_physical_state_load_at(const gchar *state_dir,
                        const gchar *bridge_name,
                        PcvPhysicalBridgeState *state,
                        GError **error)
{
    memset(state, 0, sizeof(*state));
    if (!pcv_validate_bridge_name(bridge_name)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                    "invalid bridge name in desired state");
        return FALSE;
    }
    gchar *path = _physical_state_path(state_dir, bridge_name);
                                                                    
    JsonParser *parser = json_parser_new();
    gboolean ok = FALSE;
    if (!json_parser_load_from_file(parser, path, error)) goto out;
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "physical bridge desired state is not a JSON object");
        goto out;
    }
    JsonObject *obj = json_node_get_object(root);
    gboolean legacy_v1 = json_object_has_member(obj, "version")
                         && !json_object_has_member(obj, "schema_version");
    if ((!legacy_v1 && !json_object_has_member(obj, "schema_version"))
        || !json_object_has_member(obj, "bridge")
        || !json_object_has_member(obj, "mode")
        || !json_object_has_member(obj, "physical_if")
        || !json_object_has_member(obj, "mtu")
        || !json_object_has_member(obj, "physical_was_up")) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "physical bridge desired state is incomplete");
        goto out;
    }
    gint version = (gint)json_object_get_int_member(
        obj, legacy_v1 ? "version" : "schema_version");
    const gchar *stored_bridge = json_object_get_string_member(obj, "bridge");
    const gchar *mode = json_object_get_string_member(obj, "mode");
    const gchar *physical_if = json_object_get_string_member(obj, "physical_if");
    gint mtu = (gint)json_object_get_int_member(obj, "mtu");
    if ((legacy_v1 ? version != 1 : version != PCV_PHYSICAL_NETWORK_STATE_VERSION)
        || g_strcmp0(stored_bridge, bridge_name) != 0
        || g_strcmp0(mode, "bridge") != 0
        || !pcv_validate_iface_name(physical_if)
        || mtu < 68 || mtu > 9216) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "physical bridge desired state failed schema validation");
        goto out;
    }
    state->bridge_name = g_strdup(stored_bridge);
    state->physical_if = g_strdup(physical_if);
    state->uplink_mode = g_strdup(legacy_v1 ? "dedicated"
        : json_object_get_string_member_with_default(obj, "uplink_mode", ""));
    state->phase = g_strdup(legacy_v1 ? "active"
        : json_object_get_string_member_with_default(obj, "phase", ""));
    state->mtu = mtu;
    state->physical_was_up = json_object_get_boolean_member(obj, "physical_was_up");
    state->promisc_was_on = !legacy_v1
        && json_object_get_boolean_member_with_default(obj, "promisc_was_on", FALSE);
    state->physical_mac = g_strdup(legacy_v1 ? ""
        : json_object_get_string_member_with_default(obj, "physical_mac", ""));
    state->portal_bridge_if = g_strdup(legacy_v1 ? ""
        : json_object_get_string_member_with_default(obj, "portal_bridge_if", ""));
    state->portal_if = g_strdup(legacy_v1 ? ""
        : json_object_get_string_member_with_default(obj, "portal_if", ""));
    state->bpf_sha256 = g_strdup(legacy_v1 ? ""
        : json_object_get_string_member_with_default(obj, "bpf_sha256", ""));
    state->generation = legacy_v1 ? 0
        : (guint32)json_object_get_int_member_with_default(obj, "generation", 0);

    gboolean shared = g_strcmp0(state->uplink_mode, "shared") == 0;
    gboolean dedicated = g_strcmp0(state->uplink_mode, "dedicated") == 0;
    if ((!shared && !dedicated)
        || (g_strcmp0(state->phase, "preparing") != 0
            && g_strcmp0(state->phase, "active") != 0)
        || (shared
            && (!pcv_validate_mac(state->physical_mac)
                || !pcv_validate_iface_name(state->portal_bridge_if)
                || !pcv_validate_iface_name(state->portal_if)
                || strlen(state->bpf_sha256) != 64
                || state->generation == 0))) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "physical bridge desired state failed uplink schema validation");
        goto out;
    }
    ok = TRUE;
out:
    if (!ok) _physical_state_clear(state);
    g_object_unref(parser);
    g_free(path);
    return ok;
}

                                                                                  
                                                                         
                                    
gboolean
_physical_state_remove_at(const gchar *state_dir,
                          const gchar *bridge_name,
                          GError **error)
{
    gchar *path = _physical_state_path(state_dir, bridge_name);
    if (g_unlink(path) != 0) {
        gint saved_errno = errno;
        if (saved_errno == ENOENT) {
            g_free(path);
            return TRUE;
        }
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(saved_errno),
                    "cannot remove physical bridge desired state '%s': %s",
                    path, g_strerror(saved_errno));
        g_free(path);
        return FALSE;
    }
    g_free(path);

    gint dir_fd = open(state_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir_fd < 0 || fsync(dir_fd) != 0) {
        gint saved_errno = errno;
        if (dir_fd >= 0) close(dir_fd);
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(saved_errno),
                    "cannot sync physical network state deletion: %s",
                    g_strerror(saved_errno));
        return FALSE;
    }
    close(dir_fd);
    return TRUE;
}
