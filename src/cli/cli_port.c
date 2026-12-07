  
                                                                                                  
  
                           
                                                                                            
                                                                               
                                                                              
  
                       
                                                        
   
#include "cli_port.h"

#include <errno.h>
#include <string.h>

gboolean
cli_parse_bounded_int(const gchar *text, gint64 minimum, gint64 maximum, gint64 *value_out)
{
    if (!text || !*text || !value_out)
        return FALSE;
    errno = 0;
    gchar *tail = NULL;
    gint64 value = g_ascii_strtoll(text, &tail, 10);
    if (errno == ERANGE || tail == text || !tail || *tail != '\0' ||
        value < minimum || value > maximum)
        return FALSE;
    *value_out = value;
    return TRUE;
}

gboolean
cli_secgroup_port_params(JsonObject *params, const gchar *text)
{
    gint64 port = 0;
    if (!cli_parse_bounded_int(text, 1, 65535, &port))
        return FALSE;
    json_object_set_int_member(params, "port", port);
    return TRUE;
}

                                                             
                                                      
gboolean
cli_read_line(char *buf, gsize size, FILE *in, const char **reject)
{
    gsize length = 0;
    gboolean too_long = FALSE, has_nul = FALSE;
    int c = fgetc(in);
    if (c == EOF)
        return FALSE;
    for (; c != '\n' && c != EOF; c = fgetc(in)) {
        if (c == '\r') {                                 
            int next = fgetc(in);
            if (next == '\n' || next == EOF)
                break;
            ungetc(next, in);
        }
        has_nul |= c == '\0';
        if (length < size - 1)
            buf[length++] = (char)c;
        else
            too_long = TRUE;
    }
    buf[length] = '\0';
    *reject = has_nul ? "contains a NUL byte" : too_long ? "is too long (max 4095 bytes)" : NULL;
    return TRUE;
}
