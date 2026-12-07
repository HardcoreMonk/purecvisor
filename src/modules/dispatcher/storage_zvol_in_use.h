                                                                                       
                                                                     
#pragma once
#include <glib.h>

G_BEGIN_DECLS

                                                                                          
                                                                                  
                                                                   
gboolean pcv_zvol_ref_matches(const gchar *ref, const gchar *dataset, const gchar *dev_root);

                                                                        
                                                                                      
                                           
gboolean pcv_zvol_find_vm_user(const gchar *dataset, gchar **vm_out, GError **error);

G_END_DECLS
