                                                                                                       
                                                                                    
                                                                                                      
                           
                                                        
#include "lxc_zfs_mount.h"
#include "modules/lxc/lxc_driver.h"

                                                                                                                     
                                                                                            
                                                                                                
                                     
void
pcv_lxc_zfs_mounts_ensure(PcvPollGuard *g)
{
    const gchar *list_argv[] = { "zfs", "list", "-H", "-r", "-t", "filesystem", "-o", "name,mounted,canmount,mountpoint",
                                 PCV_LXC_ZFS_BASE, NULL };
    gchar *out = nullptr;
    GError *err = nullptr;
    if (!pcv_poll_guard_spawn(g, list_argv, &out, NULL, &err)) {                                            
        g_clear_error(&err);
        g_free(out);
        return;
    }
    gchar **lines = g_strsplit(out ? out : "", "\n", -1);
    for (gchar **line = lines; *line; line++) {
        gchar **f = g_strsplit(*line, "\t", -1);
        if (g_strv_length(f) == 4 && f[0][0] && g_strcmp0(f[1], "no") == 0 && g_strcmp0(f[2], "on") == 0
            && g_strcmp0(f[3], "none") != 0 && g_strcmp0(f[3], "legacy") != 0) {
            const gchar *mount_argv[] = { "zfs", "mount", f[0], NULL };
            (void)pcv_poll_guard_spawn(g, mount_argv, NULL, NULL, &err);
            g_clear_error(&err);
        }
        g_strfreev(f);
    }
    g_strfreev(lines);
    g_free(out);
}

