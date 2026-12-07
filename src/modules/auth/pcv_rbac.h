   
                   
                                               
  
                           
                                                   
                                                    
                                        
  
          
                                    
                                                        
                                                  
  
          
                                                       
                                                               
                                               
                                                       
                                                            
  
            
                                                            
                                                                           
                                                                      
                                                                               
  
            
                                                            
                                                        
  
                      
                                                  
                                                                     
                                                                    
                         
  
           
                                                    
                                                                  
                                                       
                                   
  
         
                                                                 
                                   
                                             
  
                            
                                                       
                                   
                                                                
                                                            
                                  
                                                         
                                                  
                                
   

#ifndef PCV_RBAC_H
#define PCV_RBAC_H

#include <glib.h>
#include <json-glib/json-glib.h>

G_BEGIN_DECLS

   
           
                               
                                           
  
                                                
  
                                                             
   
typedef enum {
    PCV_ROLE_VIEWER   = 0,                                                         
    PCV_ROLE_OPERATOR = 1,                                                       
    PCV_ROLE_ADMIN    = 2                                                  
} PcvRole;

   
           
                                               
                               
  
                                                 
                                   
   
typedef struct {
    gchar  *username;                                       
    PcvRole role;                                            
    gchar  *tenant;                                                                
    gboolean totp_enrolled;                                     
    gboolean totp_confirmed;                       
} PcvUser;

                                                            

   
                 
                                                              
  
                                        
                                          
                                                        
  
                                                                
   
void pcv_rbac_init(const gchar *db_path);

   
                     
                              
  
                                   
   
void pcv_rbac_shutdown(void);

                                                              

   
                        
                       
                                      
                                                 
                                                              
                       
  
                                       
  
                                                       
   
gboolean pcv_rbac_user_create(const gchar *username,
                              const gchar *password,
                              PcvRole      role,
                              const gchar *tenant,
                              GError     **error);

   
                                                                     
                                                                                            
                                                                             
                                                     
   
typedef enum {
    PCV_RBAC_CREATE_DEFAULT            = 0,
    PCV_RBAC_CREATE_REUSE_DELETED_NAME = 1u << 0,
} PcvRbacCreateFlags;

   
                                                                                                   
                                                                              
                                                                                               
                                                   
   
gboolean pcv_rbac_user_create_ex(const gchar *username, const gchar *password, PcvRole role, const gchar *tenant,
                                 PcvRbacCreateFlags flags, gboolean *out_reused, GError **error);

   
                                                                                                          
                                                                                                   
                                                                                  
                                                       
                                                              
   
gboolean pcv_rbac_deleted_name_add(const gchar *username, gboolean *out_added, GError **error);

   
                    
                                                         
                                                  
                 
  
                                                       
                                               
   
typedef enum {
    PCV_USER_ABSENT  = 0,
    PCV_USER_PRESENT = 1,
    PCV_USER_UNKNOWN = 2
} PcvUserExistence;

   
                        
                        
  
                                                 
                       
  
                                                                     
  
                                
   
PcvUserExistence pcv_rbac_user_exists(const gchar *username);

   
                           
                        
                                                                                
                                                                                            
                                            
  
                                                                                   
                                                                        
                                                            
                                                            
   
PcvUserExistence pcv_rbac_lookup_subject(const gchar *username, PcvRole *out_role,
                                         gchar **out_identity_nonce);

   
                   
                                                                           
                                                                 
                                                        
                                                             
   
typedef enum {
    PCV_SUBJECT_OK          = 0,
    PCV_SUBJECT_REJECT      = 1,
    PCV_SUBJECT_UNAVAILABLE = 2
} PcvSubjectCheck;

   
                          
                               
                                                        
                                             
  
                                                                               
                                                                                 
                                                                              
                                                     
   
PcvSubjectCheck pcv_rbac_subject_check(const gchar *username, const gchar *identity_nonce,
                                       PcvRole *out_role);

   
                                
                                      
                                                           
                                             
  
                                                                                                
                                                          
                                           
   
PcvSubjectCheck pcv_rbac_subject_check_token(const gchar *subject, const gchar *verified_token,
                                             PcvRole *out_role);

   
                        
                     
                       
  
                                                                    
                                                                                         
                                                                                            
  
                                                      
   
gboolean pcv_rbac_user_delete(const gchar *username, GError **error);

   
                      
                                                   
                                        
  
                                            
                                         
  
                                         
                      
   
GPtrArray *pcv_rbac_user_list(void);

   
                          
                    
                  
                                                
                       
  
                     
  
                                                 
   
gboolean pcv_rbac_user_set_role(const gchar *username,
                                PcvRole      role,
                                PcvRole     *out_previous,
                                GError     **error);

   
                            
                                                 
                                                                  
                                                       
  
                                                                  
                                                                               
   
gboolean pcv_rbac_change_password(const gchar *username,
                                  const gchar *old_password,
                                  const gchar *new_password,
                                  GError     **error);

                                                               

   
                         
                    
                     
                       
  
                          
                                                          
  
                                                              
  
                                            
   
gchar *pcv_rbac_authenticate(const gchar *username,
                             const gchar *password,
                             GError     **error);

   
                            
                             
                              
                                                                                
                                
  
                                  
                                                                     
                                                 
  
                                                                    
  
                                                               
   
                                                                            
gchar *pcv_rbac_authenticate_v2(const gchar *username,
                                const gchar *password,
                                gchar      **out_refresh_token,
                                GError     **error);

   
                           
                    
                     
                       
  
                                                  
                                                        
                                               
                                              
  
                                                 
  
                                                
                 
   
gboolean pcv_rbac_password_check(const gchar *username,
                                 const gchar *password,
                                 GError     **error);

   
                                   
                                              
                                                                                      
  
                                                                             
                                                                  
                                                                  
                                                                                                 
                                                         
                                                 
  
                                                     
   
gboolean pcv_rbac_password_check_subject(const gchar *username,
                                         const gchar *password,
                                         PcvRole     *out_role,
                                         gchar      **out_identity_nonce,
                                         GError     **error);

   
                         
                                                                  
                                                                                 
                                                                                    
                                                                                
                                
  
                                                
                                                                           
                                                     
  
                                                                  
                                                       
                                              
                                                      
  
                                                                      
  
                                                
                                                      
                                     
   
gchar *pcv_rbac_issue_tokens(const gchar *username,
                             const gchar *expected_identity_nonce,
                             gchar      **out_refresh_token,
                             GError     **error);

                                                            

gchar *pcv_rbac_issue_tokens_from(const gchar *username,
                                  const gchar *expected_identity_nonce,
                                  const gchar *client_ip,
                                  gchar      **out_refresh_token,
                                  GError     **error);
   
                          
                                                          
                                                                     
                            
  
                                             
                                                      
  
                                                                      
  
                                                          
   
gchar *pcv_rbac_refresh_token(const gchar *refresh_token,
                              gchar      **out_new_refresh,
                              GError     **error);

   
                           
                          
                       
  
                                           
                                
  
                     
  
                                                       
   
gboolean pcv_rbac_revoke_session(const gchar *username, GError **error);

   
                                     
  
                             
                                      
  
                   
  
                                               
   
gint pcv_rbac_cleanup_expired_sessions(void);

   
                          
                         
  
                           
  
                                                                       
                                 
  
                                             
   
JsonArray *pcv_rbac_list_sessions(const gchar *username);

   
                                    
                                                      
                                                               
                                                                         
  
                                                         
                                                                          
  
                                                       
  
                                                            
   
[[nodiscard]] gint pcv_rbac_revoke_session_by_token(const gchar *refresh_token,
                                                    const gchar *username,
                                                    gchar      **out_username);

                                                             

   
                             
                     
                                         
  
                                                                       
                                                            
  
                                                           
                                                               
   
[[nodiscard]] gboolean pcv_rbac_check_permission(const gchar *username,
                                   const gchar *method);

   
                         
                                      
                      
  
                                                                            
                                                                      
                                             
   
[[nodiscard]] gboolean pcv_rbac_role_permits(PcvRole role, const gchar *method);

   
                       
                                                                                           
                                                                           
                                                                 
  
                                                              
   
const gchar *pcv_rbac_get_tenant(const gchar *username);

   
                                                              
                                                                      
                                                                                     
   
typedef enum {
    PCV_RBAC_TENANT_SET,
    PCV_RBAC_TENANT_ALREADY,
    PCV_RBAC_TENANT_NO_USER,
    PCV_RBAC_TENANT_ERROR
} PcvRbacTenantResult;

   
                                     
                    
                                                                                         
  
                                                                             
                                                                                 
                                                        
  
                                                                              
   
PcvRbacTenantResult pcv_rbac_user_set_tenant_if_empty(const gchar *username, const gchar *tenant);

                                                  

   
                           
                                          
                                                                        
                                                               
                       
  
                                                       
                                                   
                                           
  
                                                          
                                               
                                                    
  
                                                               
  
                                                      
                                                        
   
gchar *pcv_rbac_verify_api_key(const gchar *api_key,
                               PcvRole     *out_role,
                               GError     **error);

                                                         

   
                      
                    
  
                                  
  
                                 
  
                                      
   
gboolean pcv_rbac_is_locked(const gchar *username);

   
                                  
                    
  
                                   
  
                                   
  
                                        
   
gint pcv_rbac_get_remaining_lockout(const gchar *username);

   
                                                                
                                       
  
                                                                
   
gint pcv_rbac_get_ip_remaining_lockout(const gchar *ip);                                    
void pcv_rbac_ip_record_auth_failure(const gchar *ip);                                       
void pcv_rbac_ip_record_auth_success(const gchar *ip);                                         

                                                             

                                                          

                                                
const gchar *pcv_rbac_role_to_str(PcvRole role);

                                          
PcvRole      pcv_rbac_str_to_role(const gchar *str);

                                                
void pcv_user_free(PcvUser *u);

                                                            
                                                            
                                                                       
                                                
                                                             
                                                                    
                                                   
                                                                      
gboolean   pcv_rbac_apikey_create(const gchar *client_name, PcvRole role,
                                  const gchar *description, gint64 expires_at,
                                  gchar **out_key, GError **error);
JsonArray *pcv_rbac_apikey_list(void);                                                
gboolean   pcv_rbac_apikey_revoke(const gchar *client_name, GError **error);                          

                                                              
                                                                 
                                                              
                                                                
void pcv_rbac_perm_cache_init(void);                                     
void pcv_rbac_perm_cache_invalidate(const gchar *username);                             
gint pcv_rbac_perm_cache_check(const gchar *username, const gchar *method);                                                     
void pcv_rbac_perm_cache_set(const gchar *username, const gchar *method, gboolean allowed);                     

                                                                  
                                                          
gboolean pcv_rbac_check_user_rate(const gchar *username);                                 

                                                          

   
                        
                             
                              
  
                                          
  
                                                          
   
gboolean pcv_rbac_check_quota(const gchar *username, gint current_vm_count);

   
                      
                       
                                
                                     
  
                                          
   
gboolean pcv_rbac_set_quota(const gchar *username, gint vm_count, gint storage_gb);

                                                                                  
                                                       
                                                            
                                                  
                                               
                                                    

   
                 
                                   
  
                                                     
                                     
   
typedef struct {
    gboolean enrolled;                                
    gboolean confirmed;                            
    gint     recovery_remaining;                     
} PcvTotpStatus;

   
                        
                     
                                            
  
                                           
  
                                                                     
                                                     
                             
   
gboolean   pcv_rbac_totp_status(const gchar *username, PcvTotpStatus *out);

   
                        
                     
                                                                             
                                                                                         
                                                                                
                       
  
                                                     
                                                   
  
                                                                           
                                                      
                                                           
   
gchar     *pcv_rbac_totp_enroll(const gchar *username, const gchar *identity_nonce, GError **error);

   
                             
                    
                                                                          
                                                
                                                                      
                    
  
                                                          
                                                        
                                                         
                                                             
         
  
                                                
                                                  
                                         
   
gboolean   pcv_rbac_totp_verify_code(const gchar *username, const gchar *code,
                                     gboolean allow_recovery,
                                     gboolean *out_first_confirm, GError **error);

   
                                   
                    
                       
  
                                                  
  
                                                                
                                                               
                                     
                                                      
                                                   
   
GPtrArray *pcv_rbac_totp_generate_recovery(const gchar *username, GError **error);

   
                         
                    
                       
  
                                                                 
                                                         
          
  
                                     
                                                      
                             
   
gboolean   pcv_rbac_totp_disable(const gchar *username, GError **error);

                                                          
                                                       
gint       pcv_rbac_totp_get_remaining_lockout(const gchar *username);                                       

   
                               
                                             
  
                                                               
                                                          
                                                
  
                                       
                                                   
   
gboolean   pcv_rbac_totp_role_required(gint role);

G_END_DECLS

#endif                 
