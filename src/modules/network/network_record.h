                                                                                         
                                                                              
                                                                       
#pragma once
#include <glib.h>
#include <gio/gio.h>
#include "api/uds_server.h"

G_BEGIN_DECLS

   
                                                                               
                                         
                                 
   
const gchar *pcv_network_rundir(void);

   
                                                                               
                                                  
                                         
   
void pcv_network_rundir_set_for_test(const gchar *dir);

   
                                                                                            
                                                                              
                                          
                       
   
gboolean pcv_network_record_save(const gchar *bridge_name, const gchar *mode, const gchar *cidr);

   
                                                                                            
            
                              
   
gboolean pcv_network_bridge_has_record_at(const gchar *bridge_name, const gchar *rundir);

   
                                                                                              
                                                                                          
                                                        
                                   
   
gboolean pcv_network_delete_ownership_check_at(const gchar *bridge_name, const gchar *rundir,
                                               const gchar *sysfs_net_root, GError **error);

   
                                                                                                      
                                                                                       
                     
                                      
   
gboolean pcv_network_qos_target_is_product_at(const gchar *iface, const gchar *rundir, const gchar *state_dir);

                                                                                                                      
gboolean pcv_network_qos_target_is_product(const gchar *iface);

                                                                                                         
gboolean pcv_network_qos_refuse_foreign_iface(const gchar *iface, const gchar *rpc_id, UdsServer *server, GSocketConnection *connection);

   
                                                                                                         
                                                                                        
   
gboolean pcv_network_qos_refuse_remove(const gchar *iface, const gchar *direction, const gchar *rpc_id, UdsServer *server,
                                       GSocketConnection *connection);

                                     
typedef enum {
    PCV_OVS_DELETE_ABSENT,                               
    PCV_OVS_DELETE_OWNED,                                     
    PCV_OVS_DELETE_OVERLAY,                                                
    PCV_OVS_DELETE_REFUSED,                                
    PCV_OVS_DELETE_UNREADABLE                                  
} PcvOvsDeleteVerdict;

   
                                                                                                                  
                                                                                           
                                                                                                        
                                                                                
                                                                                                  
                         
                                                      
   
PcvOvsDeleteVerdict pcv_network_ovs_delete_judge(const gchar *find_json, const gchar *bridge_name,
                                                 gchar **condition_out);

G_END_DECLS
