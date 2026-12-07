   
                                
                                                          
  
                           
                                                                      
                              
  
                                    
   
#pragma once
#include <glib.h>

                                                    
void pcv_sg_emit_restore_failure_event(gint group_count, const GError *err);
                                                      
void pcv_sg_emit_sync_failure_event(const gchar *vm, const GError *err);
