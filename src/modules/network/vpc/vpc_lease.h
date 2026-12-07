   
                    
                                                    
  
                           
                                                                                        
                                                                                      
                                                                                        
  
                                                           
  
                                                                                   
                                                                              
   
#pragma once

#include <glib.h>

G_BEGIN_DECLS

                                                                   
gchar *pcv_vpc_lease_filter(const gchar *leases, GHashTable *mac_by_ip);

                                                                          
                                                                      
gboolean pcv_vpc_lease_prune_file(const gchar *lease_path, GHashTable *mac_by_ip, GError **error);

G_END_DECLS
