                                                                                           
                             
                                                
#include "network_record.h"
#include "network_manager.h"
#include "network_qos_rules.h"
#include "pcv_qos.h"
#include "physical_bridge_state.h"
#include "pcv_qos_tenant_sweep.h"
#include "modules/dispatcher/rpc_utils.h"
#include "vpc/vpc_manager.h"
#include <errno.h>
#include <string.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <json-glib/json-glib.h>
#include <sys/stat.h>
#include "utils/pcv_log.h"
#include "utils/pcv_validate.h"

static gchar *g_rundir_override;                

                                
const gchar *
pcv_network_rundir(void)
{
    return g_rundir_override ? g_rundir_override : PCV_NETWORK_RUNDIR;
}

                                                                        
void
pcv_network_rundir_set_for_test(const gchar *dir)
{
    g_free(g_rundir_override);
    g_rundir_override = g_strdup(dir);
}

                                               
                                 
gboolean
pcv_network_record_save(const gchar *bridge_name, const gchar *mode, const gchar *cidr)
{
    g_autofree gchar *path = g_strdup_printf("%s/dnsmasq-%s.meta", pcv_network_rundir(), bridge_name);
    g_autofree gchar *content = g_strdup_printf("{\"mode\":\"%s\",\"cidr\":\"%s\"}",
                                                mode ? mode : "nat", cidr ? cidr : "");
    if (!g_file_set_contents(path, content, -1, NULL)) {
        PCV_LOG_WARN("network", "could not write the bridge record %s", path);
        return FALSE;
    }
    if (chmod(path, 0600) != 0)
        PCV_LOG_WARN("network", "chmod 0600 failed on %s: %s", path, g_strerror(errno));
    return TRUE;
}

                                            
gboolean
pcv_network_bridge_has_record_at(const gchar *bridge_name, const gchar *rundir)
{
    if (!bridge_name || !*bridge_name)
        return FALSE;
    g_autofree gchar *name = g_strdup_printf("dnsmasq-%s.meta", bridge_name);
    g_autofree gchar *path = g_build_filename(rundir ? rundir : pcv_network_rundir(), name, NULL);
    return g_file_test(path, G_FILE_TEST_IS_REGULAR);
}

                                                                     
gboolean
pcv_network_delete_ownership_check_at(const gchar *bridge_name, const gchar *rundir,
                                      const gchar *sysfs_net_root, GError **error)
{
    g_autofree gchar *device = g_build_filename(sysfs_net_root ? sysfs_net_root : "/sys/class/net", bridge_name, NULL);
    if (!g_file_test(device, G_FILE_TEST_EXISTS) || pcv_network_bridge_has_record_at(bridge_name, rundir))
        return TRUE;
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                "bridge '%s' has no PureCVisor record — it was not created by this product, or the record was lost. "
                "Delete it on the host (ip link delete %s). force does not bypass this. Nothing was changed.",
                bridge_name, bridge_name);
    return FALSE;
}

                                                                                            
                                                  
void
pcv_network_meta_save(const gchar *bridge_name, const gchar *mode, const gchar *cidr)
{
    (void)pcv_network_record_save(bridge_name, mode, cidr);
}

                                                                         
gboolean
pcv_network_qos_target_is_product_at(const gchar *iface, const gchar *rundir, const gchar *state_dir)
{
    if (!iface || !*iface)
        return FALSE;
    if (pcv_network_bridge_has_record_at(iface, rundir))
        return TRUE;
    g_autofree gchar *name = g_strdup_printf("%s.json", iface);
    g_autofree gchar *path = g_build_filename(state_dir ? state_dir : PCV_PHYSICAL_NETWORK_STATE_DIR, name, NULL);
    return g_file_test(path, G_FILE_TEST_IS_REGULAR);
}

                                                       
gboolean
pcv_network_qos_target_is_product(const gchar *iface)
{
    return pcv_network_qos_target_is_product_at(iface, NULL, NULL)
        || pcv_vpc_bridge_is_managed(iface)
        || pcv_qos_iface_is_managed(iface)
        || pcv_qos_iface_was_expected(iface);
}

                                                   
gboolean
pcv_network_qos_refuse_foreign_iface(const gchar *iface, const gchar *rpc_id, UdsServer *server, GSocketConnection *connection)
{
    if (pcv_network_qos_target_is_product(iface)) return FALSE;
    gchar *e = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_CONFLICT,
        "This interface is not managed by PureCVisor — network.qos.* only changes bridges and VM interfaces the product manages. Nothing was changed.");
    pure_uds_server_send_response(server, connection, e);
    g_free(e);
    return TRUE;
}

                                                                          
gboolean
pcv_network_qos_refuse_remove(const gchar *iface, const gchar *direction, const gchar *rpc_id, UdsServer *server,
                              GSocketConnection *connection)
{
    if (!pcv_validate_iface_name(iface)) {
        gchar *e = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_INVALID_PARAMS, "Invalid interface name");
        pure_uds_server_send_response(server, connection, e);
        g_free(e);
        return TRUE;
    }
    if (pcv_network_qos_rules_has(iface, direction))
        return FALSE;
    return pcv_network_qos_refuse_foreign_iface(iface, rpc_id, server, connection);
}

                                     
static const gchar *
_ovs_json_string(JsonArray *array, guint index)
{
    JsonNode *node = json_array_get_element(array, index);
    return node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING
        ? json_node_get_string(node) : NULL;
}

                             
static JsonArray *
_ovs_json_array(JsonArray *array, guint index)
{
    JsonNode *node = json_array_get_element(array, index);
    return node && JSON_NODE_HOLDS_ARRAY(node) ? json_node_get_array(node) : NULL;
}

                                                                             
PcvOvsDeleteVerdict
pcv_network_ovs_delete_judge(const gchar *find_json, const gchar *bridge_name, gchar **condition_out)
{
    *condition_out = NULL;
    g_autoptr(JsonParser) parser = json_parser_new();
    if (!find_json || !json_parser_load_from_data(parser, find_json, -1, NULL))
        return PCV_OVS_DELETE_UNREADABLE;
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root))
        return PCV_OVS_DELETE_UNREADABLE;
    JsonObject *table = json_node_get_object(root);
    JsonNode *headings_node = json_object_get_member(table, "headings");
    JsonNode *data_node = json_object_get_member(table, "data");
    if (!headings_node || !JSON_NODE_HOLDS_ARRAY(headings_node) || !data_node || !JSON_NODE_HOLDS_ARRAY(data_node))
        return PCV_OVS_DELETE_UNREADABLE;
    JsonArray *headings = json_node_get_array(headings_node);
    JsonArray *data = json_node_get_array(data_node);
    if (json_array_get_length(headings) != 2 || g_strcmp0(_ovs_json_string(headings, 0), "name") != 0
        || g_strcmp0(_ovs_json_string(headings, 1), "external_ids") != 0)
        return PCV_OVS_DELETE_UNREADABLE;
    if (json_array_get_length(data) == 0)
        return PCV_OVS_DELETE_ABSENT;

    JsonArray *row = json_array_get_length(data) == 1 ? _ovs_json_array(data, 0) : NULL;
    if (!row || json_array_get_length(row) != 2 || g_strcmp0(_ovs_json_string(row, 0), bridge_name) != 0)
        return PCV_OVS_DELETE_UNREADABLE;
    JsonArray *ids = _ovs_json_array(row, 1);
    if (!ids || json_array_get_length(ids) != 2 || g_strcmp0(_ovs_json_string(ids, 0), "map") != 0)
        return PCV_OVS_DELETE_UNREADABLE;
    JsonArray *pairs = _ovs_json_array(ids, 1);
    if (!pairs)
        return PCV_OVS_DELETE_UNREADABLE;

    const gchar *overlay_owner = NULL;
    const gchar *product_owner = NULL;
    for (guint i = 0; i < json_array_get_length(pairs); i++) {
        JsonArray *pair = _ovs_json_array(pairs, i);
        if (!pair || json_array_get_length(pair) != 2)
            return PCV_OVS_DELETE_UNREADABLE;
        const gchar *key = _ovs_json_string(pair, 0);
        const gchar *value = _ovs_json_string(pair, 1);
        if (!key || !value)
            return PCV_OVS_DELETE_UNREADABLE;
        if (strcmp(key, "pcv_overlay_owner") == 0)
            overlay_owner = value;
        else if (strcmp(key, "purecvisor-owner") == 0)
            product_owner = value;
    }
    if (overlay_owner && *overlay_owner)
        return PCV_OVS_DELETE_OVERLAY;
    if (g_strcmp0(product_owner, "dpdk-bridge") == 0)
        *condition_out = g_strdup("external_ids:purecvisor-owner=dpdk-bridge");
    return *condition_out ? PCV_OVS_DELETE_OWNED : PCV_OVS_DELETE_REFUSED;
}
