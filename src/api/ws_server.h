#ifndef PURECVISOR_WS_SERVER_H
#define PURECVISOR_WS_SERVER_H

   
                    
                                              
  
                           
                                                   
                                                    
                                        
  
                                                      
                                                     
                                                    
  
                                                                 
              
                                                        
                                                    
                            
  
             
                                     
                                                    
                                   
                                               
                                                 
  
                                  
                                           
                                                           
                                               
  
          
                                                          
                                  
                             
  
            
                                                                                     
                                                      
                                                                         
                                               
                                                    
  
          
                                                                    
                                                        
                                                             
                                         
  
                      
      
                                                          
                                       
      
                                                                 
   

#include <glib.h>
#include "utils/pcv_job_recovery.h"
#include <libsoup/soup.h>

G_BEGIN_DECLS

   
                                                    
  
                                                  
  
                                               
                                                  
                                                    
  
                                             
                                            
                                                  
                                    
   
void pcv_ws_server_init(SoupServer *soup);

   
                                        
  
                                          
  
                                               
                                      
                                  
   
void pcv_ws_server_shutdown(void);
                                                                  
gboolean pcv_ws_server_is_quiescent(void);

   
                                                
  
                                            
  
                                   
                                       
  
                                                              
                                                    
                                                                                                            
  
                                                               
                                                                
                                                           
                                                     
                                                    
   
void pcv_ws_broadcast(const gchar *type, const gchar *payload_json);

   
                                         
  
                                            
  
                                                        
                  
  
                                            
  
                                      
   
gint pcv_ws_client_count(void);

   
                                                                               
  
                                                   
  
                                                             
                                                                             
                                                                   
                                                                            
                                            
   
void pcv_ws_close_subject(const gchar *username);

   
                                                                                                              
                                                                                
                                                                 
   
void pcv_ws_close_vm_streams(const gchar *uuid);

   
                                                      
  
                                                      
  
                                       
                                           
  
         
void pcv_ws_close_vnc_above_role(const gchar *username, gint kept_role);
void pcv_ws_close_vnc_sessions(const gchar *username);
void pcv_ws_close_vnc_token(const gchar *jti);
                                                       
                                                    
                                                  
  
                                                              
                                                            
                                                  
  
                                          
                                             
                                                   
                                      
   
void pcv_ws_broadcast_job_complete(const gchar *job_id, const gchar *method,
                                    const gchar *status, const gchar *error_msg);

   
                                                                       
  
                                                              
  
                                                                                   
                                                               
                                                          
                                                  
  
                         
                            
                                                   
                                      
   
void pcv_ws_broadcast_job_complete_mt(const gchar *job_id, const gchar *method,
                                       const gchar *status, const gchar *error_msg);

   
                                                                                                                 
                                                                                                    
                                                                               
                                           
   
void pcv_ws_broadcast_job_complete_scoped(const gchar *job_id, const gchar *method, const gchar *status,
                                          const gchar *error_msg, const gchar *actor, const gchar *actor_tenant);

                                                            
                                                      
                                  
void pcv_ws_finish_job(PcvJobRef *ref, PcvJobStatus status,
                       const gchar *result, const gchar *error);


G_END_DECLS

#endif                             
