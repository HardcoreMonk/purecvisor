   
                   
                                                 
  
                                                                                              
                                                                                                         
                                               
   
#pragma once

#include <glib.h>
#include <json-glib/json-glib.h>
#include <stdio.h>

                                                     
gboolean cli_parse_bounded_int(const gchar *text, gint64 minimum, gint64 maximum, gint64 *value_out);

                                                                                        
gboolean cli_secgroup_port_params(JsonObject *params, const gchar *text);

                                                                                     
                                                                                 
                                                    
gboolean cli_read_line(char *buf, gsize size, FILE *in, const char **reject);
