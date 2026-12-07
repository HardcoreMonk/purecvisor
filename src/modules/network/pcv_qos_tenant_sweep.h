                                                                                                      
                                                                                                           
                                                        
#pragma once
#include <glib.h>

G_BEGIN_DECLS

   
                                                                                                                  
                                                                       
                                                                           
   
GPtrArray *pcv_qos_parse_tenant_class_show(const gchar *output);

   
                                                                                                             
                                                                                    
                                     
   
guint pcv_qos_sweep_tenant_classes(const GPtrArray *keep);

   
                                                                                                
                                                         
   
void pcv_qos_vm_ifaces_note(const gchar *vm, const GPtrArray *ifaces);

   
                                                                                                
                                              
   
void pcv_qos_expected_ifaces_remember(const GPtrArray *expected);

   
                                                                                       
                              
   
gboolean pcv_qos_iface_was_expected(const gchar *iface);

G_END_DECLS
