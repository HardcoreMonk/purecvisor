   
                    
                                        
  
                           
                                                                           
                                                                         
                                                 
  
                                                   
   
#include "vpc_lease.h"

#include <arpa/inet.h>
#include <string.h>

                                                                         
static gboolean
_lease_line_is_stale(const gchar *line, GHashTable *mac_by_ip)
{
    g_auto(GStrv) f = g_strsplit(line, " ", 4);
    if (g_strv_length(f) < 3 || !*f[0] || f[0][strspn(f[0], "0123456789")] != '\0')
        return FALSE;
    if (strlen(f[1]) != 17)
        return FALSE;
    for (guint i = 0; i < 17; i++)
        if (i % 3 == 2 ? f[1][i] != ':' : !g_ascii_isxdigit(f[1][i]))
            return FALSE;
    struct in_addr addr;
    if (inet_pton(AF_INET, f[2], &addr) != 1)
        return FALSE;
    const gchar *mac = g_hash_table_lookup(mac_by_ip, f[2]);
    return !mac || g_ascii_strcasecmp(mac, f[1]) != 0;
}

gchar *
pcv_vpc_lease_filter(const gchar *leases, GHashTable *mac_by_ip)
{
    GString *out = g_string_new(NULL);
    for (const gchar *start = leases; *start;) {
        const gchar *newline = strchr(start, '\n');
        gsize length = newline ? (gsize)(newline - start) : strlen(start);
        gsize with_end = length + (newline ? 1 : 0);
        g_autofree gchar *line = g_strndup(start, length);
        if (!_lease_line_is_stale(line, mac_by_ip))
            g_string_append_len(out, start, (gssize)with_end);
        start += with_end;
    }
    return g_string_free(out, FALSE);
}

gboolean
pcv_vpc_lease_prune_file(const gchar *lease_path, GHashTable *mac_by_ip, GError **error)
{
    g_autofree gchar *text = NULL;
    g_autoptr(GError) read_error = NULL;
    if (!g_file_get_contents(lease_path, &text, NULL, &read_error)) {
        if (g_error_matches(read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
            return TRUE;
        g_propagate_prefixed_error(error, g_steal_pointer(&read_error),
                                   "dnsmasq 임대 파일을 읽지 못했습니다: ");
        return FALSE;
    }
    g_autofree gchar *kept = pcv_vpc_lease_filter(text, mac_by_ip);
    return g_str_equal(text, kept) || g_file_set_contents(lease_path, kept, -1, error);
}
