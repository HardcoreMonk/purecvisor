   
                                
                                                                                                       
  
                                                                                             
                                                                            
                                                                             
                                                                    
   
#ifndef PURECVISOR_PHYSICAL_BRIDGE_STATE_H
#define PURECVISOR_PHYSICAL_BRIDGE_STATE_H

#include <glib.h>

#define PCV_PHYSICAL_NETWORK_STATE_DIR "/var/lib/purecvisor/networks"
#define PCV_PHYSICAL_NETWORK_STATE_VERSION 2

typedef struct {
    gchar *bridge_name;
    gchar *physical_if;
    gchar *uplink_mode;
    gchar *phase;
    gchar *physical_mac;
    gchar *portal_bridge_if;
    gchar *portal_if;
    gchar *bpf_sha256;
    gint mtu;
    gboolean physical_was_up;
    gboolean promisc_was_on;
    guint32 generation;
} PcvPhysicalBridgeState;

                                                                   
gchar   *_physical_state_path(const gchar *state_dir, const gchar *bridge_name);
                                                             
void     _physical_state_clear(PcvPhysicalBridgeState *state);
                                  
gboolean _physical_state_save_full_at(const gchar *state_dir, const PcvPhysicalBridgeState *state, GError **error);
                                              
gboolean _physical_state_load_at(const gchar *state_dir, const gchar *bridge_name,
                                 PcvPhysicalBridgeState *state, GError **error);
                                   
gboolean _physical_state_remove_at(const gchar *state_dir, const gchar *bridge_name, GError **error);

#endif                                         
