   
                    
                                                                            
  
                           
                                                                                 
                                                                                      
                                                                        
                                                                
                                              
                                                                                
                                                                                  
                                                                
                                                                                  
                                                                                                   
                                                                                  
                                                                            
  
                                                                         
                                                            
                                                                                 
  
                                                                    
                                                           
                                                              
   
#ifndef PURECVISOR_NM_UPLINK_H
#define PURECVISOR_NM_UPLINK_H

#include <glib.h>

                                                                    
                                                                        
                                             
#define PCV_NM_UPLINK_VIEW_BUDGET_SEC 15

                                                             
#define PCV_NM_UPLINK_GUIDE_TITLE "전용 업링크와 NetworkManager"

                                                                    
typedef struct PcvNmView PcvNmView;

   
                                           
                                                                                     
                                                                     
                                                              
                                                                             
   
PcvNmView *pcv_nm_uplink_view_take_at(const gchar *nm_root, guint budget_sec);

   
                                                                           
                                                                              
                                                           
   
PcvNmView *pcv_nm_uplink_view_take_for(const gchar *state_dir);

   
                                                     
                                                                
                                                                                  
                                              
   
gboolean pcv_nm_uplink_view_allows(const PcvNmView *view, const gchar *iface, GError **error);

                                         
void pcv_nm_uplink_view_free(PcvNmView *view);

#endif                             
