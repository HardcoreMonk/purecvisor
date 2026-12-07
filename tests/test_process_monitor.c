                                                                                        
                                                                             
                                                  
                                                              
                   
                               
  
                                           
  
                                                      
                                                    
                                                    
   
#include <glib.h>

#include "modules/daemons/process_monitor.h"

                                                                    
static void
test_shutdown_is_prompt(void)
{
    pcv_process_monitor_init();
    g_usleep(200 * 1000);

    gint64 t0 = g_get_monotonic_time();
    pcv_process_monitor_shutdown();
    gint64 elapsed_us = g_get_monotonic_time() - t0;

                                                                           
                                                
    g_assert_cmpint(elapsed_us, <, 10 * G_USEC_PER_SEC);
}

                                                 
static void
test_shutdown_without_init_and_twice_is_safe(void)
{
    pcv_process_monitor_shutdown();

    pcv_process_monitor_init();
    pcv_process_monitor_shutdown();
    pcv_process_monitor_shutdown();

                       
    pcv_process_monitor_init();
    pcv_process_monitor_shutdown();
}

static gboolean
is_fake_vm(gint pid, gpointer data)
{
    guint *asked = data;
    (*asked)++;
    return pid == 550 || pid == 599 || pid == 3;
}

static void
test_vm_pids_come_first(void)
{
    g_autoptr(GArray) pids = g_array_new(FALSE, FALSE, sizeof(gint));
    for (gint pid = 1; pid <= 600; pid++)
        g_array_append_val(pids, pid);
    guint asked = 0;
    pcv_process_monitor_order_vm_first(pids, is_fake_vm, &asked);
    g_assert_cmpuint(pids->len, ==, 600);
    g_assert_cmpuint(asked, ==, 600);
    static const gint head[] = {3, 550, 599, 1, 2, 4, 5};
    for (guint i = 0; i < G_N_ELEMENTS(head); i++)
        g_assert_cmpint(g_array_index(pids, gint, i), ==, head[i]);
    g_assert_cmpint(g_array_index(pids, gint, 599), ==, 600);
    guint64 sum = 0;
    for (guint i = 0; i < pids->len; i++)
        sum += (guint)g_array_index(pids, gint, i);
    g_assert_cmpuint(sum, ==, 600 * 601 / 2);
}

void
test_process_monitor_register(void)
{
    g_test_add_func("/process_monitor/vm_pids_come_first", test_vm_pids_come_first);
    g_test_add_func("/process_monitor/shutdown_is_prompt", test_shutdown_is_prompt);
    g_test_add_func("/process_monitor/shutdown_without_init_and_twice_is_safe",
                    test_shutdown_without_init_and_twice_is_safe);
}
