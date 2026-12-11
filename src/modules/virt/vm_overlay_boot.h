                           
                                                                                                         
                                                                                          
                                                                                 
                       
                                                                                     
#ifndef PCV_VM_OVERLAY_BOOT_H
#define PCV_VM_OVERLAY_BOOT_H

#include <glib.h>
#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>

G_BEGIN_DECLS

                                                          
typedef enum {
    PCV_OVERLAY_META_NONE = 0,                                      
    PCV_OVERLAY_META_OVERLAY,                                        
    PCV_OVERLAY_META_UNREADABLE                   
} PcvOverlayMetaState;

                 
typedef enum {
    PCV_OVERLAY_BOOT_KEEP = 0,
    PCV_OVERLAY_BOOT_STOP,
    PCV_OVERLAY_BOOT_WARN_UNREADABLE
} PcvOverlayBootVerdict;

   
                             
                              
  
                                                                              
                                                                                       
                                        
              
   
PcvOverlayMetaState pcv_vm_overlay_meta_state(virDomainPtr dom);

   
                               
                              
                                                                   
                                                     
  
                                                                                             
                                                
                                                    
              
   
PcvOverlayBootVerdict pcv_vm_overlay_boot_verdict(PcvOverlayMetaState meta, gboolean endpoint_present, gboolean tap_in_root);

   
                                   
                               
  
                                                                                       
                                                                                       
                                                                                
                                               
                                                                                     
   
GHashTable *pcv_vm_overlay_wired_member_vms(GError **error);

   
                                       
                                           
                                                                                      
  
                                                                                         
                                                                                   
                                                     
                                                            
                    
   
guint pcv_vm_overlay_reap_unwired_running(GHashTable *running, GHashTable *wired);

   
                             
                              
                                 
                                                                                           
  
                                                                                   
                                                                                                       
                                 
                      
   
gboolean pcv_vm_overlay_boot_guard(virDomainPtr dom, const gchar *name, GHashTable *wired);

G_END_DECLS

#endif                            
