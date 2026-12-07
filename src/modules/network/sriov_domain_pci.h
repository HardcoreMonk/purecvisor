                                                                            
                                                       
#pragma once
#include <glib.h>

                                                                                      
                               
gboolean pcv_sriov_live_domain_has_pci(const gchar *virsh_path, const gchar *vm_name,
                                       guint domain, guint bus, guint slot, guint function,
                                       gboolean *present_out, GError **error);

                                                                      
                                                                          
gboolean pcv_sriov_other_domain_uses_pci(const gchar *virsh_path, const gchar *vm_name,
                                         guint domain, guint bus, guint slot, guint function,
                                         gboolean *used_out, GError **error);
