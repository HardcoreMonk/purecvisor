                                                                                                   
                                                                                                                                   
                                                                     
                                                              
#include "network_manager.h"
#include "network_record.h"
#include "modules/dispatcher/rpc_utils.h"
#include "utils/pcv_spawn.h"
#include "utils/pcv_validate.h"

                                            
static void
_ovs_delete_reply_error(UdsServer *server, GSocketConnection *connection, const gchar *rpc_id, gint code,
                        const gchar *message)
{
    g_autofree gchar *response = pure_rpc_build_error_response(rpc_id, code, message);
    pure_uds_server_send_response(server, connection, response);
}

   
                                                                                      
  
                                                                               
                                                                               
                                                                                  
                                             
                                                                           
   
void handle_network_ovs_delete_request(JsonObject *params, const gchar *rpc_id,
                                       UdsServer *server, GSocketConnection *connection)
{
    const gchar *br = pcv_rpc_params_get_string(params, "bridge");
    if (!br || br[0] == '\0') {
        _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_INVALID_PARAMS, "Missing parameter: bridge");
        return;
    }
                                                                                    
    if (!pcv_validate_bridge_name(br) || br[0] == '-') {
        _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_INVALID_PARAMS, "Invalid bridge name");
        return;
    }

    g_autofree gchar *name_match = g_strdup_printf("name=%s", br);
    const gchar *find_argv[] = {"ovs-vsctl", "--timeout=5", "--format=json", "--columns=name,external_ids",
                                "find", "Bridge", name_match, NULL};
    g_autofree gchar *rows = NULL;
    g_autoptr(GError) error = NULL;
    if (!pcv_spawn_sync(find_argv, &rows, NULL, &error)) {
        g_autofree gchar *msg = g_strdup_printf("OVS bridge delete failed: ownership query: %s",
                                                error ? error->message : "unknown");
        _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
        return;
    }

    g_autofree gchar *owner_condition = NULL;
    PcvOvsDeleteVerdict verdict = pcv_network_ovs_delete_judge(rows, br, &owner_condition);
    if (verdict == PCV_OVS_DELETE_UNREADABLE) {
        _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION,
                                "OVS bridge delete failed: could not read the ownership query. Nothing was changed.");
        return;
    }
    if (verdict == PCV_OVS_DELETE_REFUSED) {
        g_autofree gchar *msg = g_strdup_printf(
            "OVS bridge '%s' has no PureCVisor ownership mark; refusing delete. If it is yours, delete it on the host "
            "(ovs-vsctl del-br %s). Nothing was changed.", br, br);
        _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
        return;
    }

    if (verdict == PCV_OVS_DELETE_ABSENT) {
        const gchar *list_argv[] = {"ovs-vsctl", "--timeout=5", "list-br", NULL};
        g_autofree gchar *listing = NULL;
        if (!pcv_spawn_sync(list_argv, &listing, NULL, &error) || !listing) {
            g_autofree gchar *msg = g_strdup_printf("OVS bridge delete failed: bridge list: %s",
                                                    error ? error->message : "unknown");
            _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
            return;
        }
        g_auto(GStrv) names = g_strsplit(listing, "\n", -1);
        if (g_strv_contains((const gchar *const *)names, br)) {
            g_autofree gchar *msg = g_strdup_printf(
                "OVS bridge '%s' has no ownership record (VLAN fake bridge); refusing delete. If it is yours, delete "
                "it on the host (ovs-vsctl del-br %s). Nothing was changed.", br, br);
            _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
            return;
        }
    }

    if (verdict == PCV_OVS_DELETE_OVERLAY) {
        g_autofree gchar *msg = g_strdup_printf(
            "OVS bridge '%s' belongs to an overlay network; use overlay.delete (if the overlay record is gone, "
            "ovs-vsctl del-br %s on the host). Nothing was changed.", br, br);
        _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
        return;
    }

    if (verdict == PCV_OVS_DELETE_OWNED) {
        const gchar *ports_argv[] = {"ovs-vsctl", "--timeout=5", "list-ports", br, NULL};
        g_autofree gchar *ports = NULL;
        if (!pcv_spawn_sync(ports_argv, &ports, NULL, &error)) {
            g_autofree gchar *msg = g_strdup_printf("OVS bridge delete failed: port query: %s",
                                                    error ? error->message : "unknown");
            _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
            return;
        }
        if (!ports || *g_strstrip(ports)) {
            g_autofree gchar *msg = g_strdup_printf(
                "OVS bridge '%s' still has ports; refusing delete. Remove them first, or use dpdk.bridge.delete. "
                "Nothing was changed.", br);
            _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
            return;
        }
        const gchar *delete_argv[] = {"ovs-vsctl", "--timeout=5", "--", "wait-until", "Bridge", br, owner_condition,
                                      "--", "del-br", br, NULL};
        if (!pcv_spawn_sync(delete_argv, NULL, NULL, &error)) {
            g_autofree gchar *msg = g_strdup_printf("OVS bridge delete failed: %s",
                                                    error ? error->message : "unknown");
            _ovs_delete_reply_error(server, connection, rpc_id, PURE_RPC_ERR_ZFS_OPERATION, msg);
            return;
        }
        g_message("[OVS] Bridge '%s' deleted.", br);
    }

    JsonObject *res = json_object_new();
    json_object_set_string_member(res, "status", "success");
    json_object_set_string_member(res, "bridge", br);
    JsonNode *node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(node, res);
    g_autofree gchar *response = pure_rpc_build_success_response(rpc_id, node);
    pure_uds_server_send_response(server, connection, response);
}
