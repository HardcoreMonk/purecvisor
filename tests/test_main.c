






                                                                           

                                                              
                                                                       
                                                                             
                    
  
                                                                               
                                   
                                                                               
                                        
                                                          
  
          
                                               
                                                      
                                                               
  
                                                                        
                                                                           
                                         
  
                  
                                                                 
                                                           
                                              
                                           
  
               
                                                       
                                                    
                                                       
                       
  
                         
                                                             
                                                
                                               
                                                         
                                                
                                                                               
   

#include <glib.h>

#include "test_host_isolation.h"

                                                                                       
#include <sched.h>
#include <fcntl.h>
#include <sys/mount.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>

void test_validate_register(void);
void test_circuit_breaker_register(void);
void test_restart_breaker_register(void);                             
void test_self_healing_restart_register(void);                                           
void test_self_healing_anomaly_register(void);                                            
void test_cancellable_map_register(void);
void test_cpu_allocator_register(void);
void test_vm_start_pin_register(void);
void test_config_register(void);
void test_vm_signals_register(void);                   
void test_spawn_launcher_register(void);               
void test_jwt_register(void);                                 
void test_totp_register(void);                                    
void test_rbac_totp_register(void);                                                                  
void test_rbac_logout_scope_register(void);
void test_network_register(void);                            
void test_network_qos_rules_register(void);
void test_network_guest_fw_register(void);
void test_vpc_model_register(void);                                               
void test_vpc_mgmt_guard_register(void);
void test_vpc_policy_register(void);                                              
void test_vpc_nic_filter_register(void);
void test_vpc_store_register(void);                                        
void test_vpc_fence_register(void);
void test_vpc_rbac_register(void);                                              
void test_security_group_register(void);                             
void test_sg_nft_builder_register(void);                                 
void test_container_register(void);                          
void test_container_owner_scope_register(void);                                             
void test_privdrop_register(void);                         
void test_ovn_register(void);                           
void test_guest_ip_register(void);
void test_rpc_singleflight_register(void);
void test_guest_agent_exec_register(void);
void test_guest_exec_request_register(void);
void test_poll_async_register(void);
void test_rpc_offload_register(void);
void test_proc_state_register(void);
void test_mainloop_guard_register(void);
void test_dpdk_register(void);                                   
void test_dpdk_pmd_register(void);
void test_sriov_register(void);                                
void test_uring_register(void);                                    
void test_handler_params_register(void);                    
void test_validate_ext_register(void);                          
void test_vm_config_register(void);                     
void test_vm_clone_plan_register(void);                           
void test_disk_image_guard_register(void);
void test_alert_basic_register(void);                      
void test_alert_silence_register(void);                                           
void test_alert_dlq_register(void);                                            
void test_update_check_register(void);                                         
void test_backup_basic_register(void);                     
void test_replication_hostkey_register(void);
void test_lxc_basic_register(void);                           
void test_lxc_driver_register(void);
void test_lxc_ns_exec_register(void);
void test_lxc_unit_register(void);
void test_lxc_limits_register(void);
void test_container_health_register(void);
void test_lxc_mountinfo_register(void);
void test_lxc_userns_register(void);
void test_lxc_volume_guard_register(void);
void test_lxc_volume_mount_register(void);
void test_lxc_volume_detach_register(void);
void test_lxc_clone_register(void);
void test_resource_registry_register(void);
void test_rbac_tenant_register(void);
void test_resource_gate_register(void);
void test_vm_read_scope_register(void);
void test_vm_config_history_norm_register(void);
void test_vm_config_history_decide_register(void);
void test_vm_config_history_view_register(void);
void test_vm_config_history_store_register(void);
void test_vm_config_history_worker_register(void);
void test_vm_config_history_nudge_register(void);
void test_vm_config_history_handler_register(void);
void test_vm_read_filter_register(void);
void test_container_read_scope_register(void);
void test_vm_read_precheck_register(void);
void test_vm_owner_register(void);
void test_vm_owner_meta_register(void);
void test_resource_domain_refs_register(void);
void test_ws_basic_register(void);                             
void test_hotreload_register(void);                        
void test_txn_register(void);                             
void test_worker_pool_register(void);                           
void test_job_queue_register(void);                        
void test_job_scope_register(void);
void test_vm_state_register(void);                         
void test_log_register(void);                         
void test_conn_pool_register(void);                          
void test_virt_open_register(void);
void test_zfs_register(void);                                 
void test_zfs_exec_register(void);
void test_lio_register(void);                                                       
void test_iscsi_register(void);                                                       
void test_vm_manager_register(void);                                 
void test_rest_middleware_register(void);                      
void test_rest_body_limit_register(void);
void test_rest_auth_register(void);                                         
void test_rpc_utils_register(void);                               
void test_rpc_completion_register(void);                                            
void test_hw_ids_register(void);
void test_host_device_scan_register(void);
void test_host_device_view_register(void);
void test_host_hardware_inventory_register(void);
void test_monitor_arp_register(void);
void test_rpc_parse_guarded_register(void);                                  
void test_drain_register(void);                                        
void test_ai_agent_register(void);                                 
void test_prometheus_register(void);                               
void test_plugin_register(void);                                  
void test_snapshot_rollback_register(void);                     
void test_ova_import_xml_register(void);
void test_bootstrap_register(void);                                   
void test_bootstrap_rpc_registration_register(void);                                  
void test_security_event_register(void);                                           
void test_security_store_register(void);                                            
void test_security_policy_register(void);                                     
void test_security_event_bounds_register(void);
void test_security_actions_register(void);                                          
void test_hids_file_integrity_register(void);                                      
void test_vm_iface_register(void);                                                
void test_vm_vnet_cache_register(void);                       
void test_tenant_overlay_register(void);                                     
void test_tls_autogen_register(void);                                                    
void test_rest_transport_register(void);                                   
void test_rest_public_render_register(void);
void test_rest_client_identity_register(void);                          
void test_rest_exposure_register(void);
void test_bpf_manifest_register(void);                                         
void test_bpf_integration_register(void);                                                            
void test_lsm_mounts_register(void);
void test_shared_bridge_integration_register(void);                                              
void test_qos_register(void);                                                             
void test_qos_chaos_register(void);                                                                  
void test_qos_integration_register(void);                                                           
                                                                                             
void test_trace_register(void);                                                                 
void test_trace_integration_register(void);                                                             
void test_telemetry_reconnect_guard_register(void);
void test_virt_listener_guard_register(void);
void test_suricata_register(void);                                                               
void test_suricata_ips_register(void);                                            
void test_suricata_ips_rules_register(void);                                                        
void test_suricata_integration_register(void);                                                                             
extern void test_undefine_debounce_register(void);                                         
void test_secure_register(void);                                                        
void test_vm_death_class_register(void);                                   
void test_cgroup_psi_register(void);                                              
void test_vm_diag_register(void);
void test_vm_diag_view_register(void);
void test_process_monitor_register(void);
void test_anomaly_autowatch_register(void);                                                   
void test_apikey_register(void);                                                 
void test_rbac_user_exists_register(void);                                  
void test_rbac_identity_register(void);
void test_rbac_login_enum_register(void);
void test_principal_names_register(void);
void test_rbac_names_register(void);
void test_auth_names_handler_register(void);
void test_rest_login_register(void);
void test_sec_consistency_register(void);
void test_pbkdf2_verify_register(void);                                        
void test_password_rotation_register(void);
void test_snapshot_fallback_register(void);
void test_handler_snapshot_verify_register(void);                                           
void test_handler_vm_batch_register(void);                                                     
void test_vm_batch_queue_register(void);
void test_snapshot_restart_policy_register(void);
void test_vm_delete_status_register(void);
void test_vm_delete_plan_register(void);
void test_hotplug_flags_register(void);                                                                               
void test_hotplug_nic_xml_register(void);                                                          
void test_hotplug_disk_xml_register(void);
void test_hotplug_usb_xml_register(void);
void test_vm_boot_autostart_register(void);
void test_vnc_port_xml_register(void);
void test_ws_send_register(void);
void test_audit_chain_register(void);                                                        
void test_webpush_crypto_register(void);                                                            
void test_webpush_register(void);                                                          

  
                   
  
                                                      
                                                                 
                                 
  
                                               
                                      
   
static void
_test_log_handler(const gchar    *log_domain,
                  GLogLevelFlags  log_level,
                  const gchar    *message,
                  gpointer        user_data)
{
    (void)user_data;

    if (log_level & G_LOG_LEVEL_WARNING) {
                                                 
        g_test_message("WARN [%s] %s",
                       log_domain ? log_domain : "?", message);
        return;                    
    }

                               
    g_log_default_handler(log_domain, log_level, message, user_data);
}

  
                                 
  
                                                                  
static int
_clone_host_mount(const char *path)
{
    int fd = open_tree(AT_FDCWD, path, OPEN_TREE_CLONE | OPEN_TREE_CLOEXEC | AT_RECURSIVE);
    if (fd < 0) {
        fprintf(stderr, "FATAL: PCV_BPF_LIVE=1 호스트 mount 복제 실패(%s): %s\n",
                path, strerror(errno));
        _exit(1);
    }
    return fd;
}



static void
_attach_host_mount(int fd, const char *path)
{
    if (move_mount(fd, "", AT_FDCWD, path, MOVE_MOUNT_F_EMPTY_PATH) != 0) {
        fprintf(stderr, "FATAL: PCV_BPF_LIVE=1 호스트 mount 재부착 실패(%s): %s\n",
                path, strerror(errno));
        _exit(1);
    }
    close(fd);
}





                                                               
                                                        
                                                    
                                                       
                                                  
                                               
                                          
  
                                                        
                                             
   
static void
_isolate_netns(void)
{
    if (geteuid() != 0) {
        return;
    }

    if (unshare(CLONE_NEWNET | CLONE_NEWNS) != 0) {
        fprintf(stderr,
                "FATAL: root 로 test_runner 를 실행하려 했으나 network "
                "및 mount namespace 격리에 실패했습니다: %s\n"
                "격리 없이 root 로 테스트를 계속하면 /security_group 스위트가 "
                "호스트 네트워크에 nft drop 체인을 설치해 네트워크 전체가 "
                "다운될 수 있습니다 (2026-07-04 gti12 장애 재현). 실행을 "
                "중단합니다.\n",
                strerror(errno));
        _exit(1);
    }

                                                               

    const gboolean shared_bridge_live = pcv_test_live_opt_in("PCV_SHARED_BRIDGE_LIVE");
    const gboolean bpf_live = pcv_test_live_opt_in("PCV_BPF_LIVE");
    if (shared_bridge_live && bpf_live) {
        fprintf(stderr,
                "FATAL: PCV_SHARED_BRIDGE_LIVE=1 과 PCV_BPF_LIVE=1 은 /sys/fs/bpf 요구가 달라 "
                "동시에 실행할 수 없습니다. -p /network/shared_bridge_packet_path 와 -r /bpf 를 따로 "
                "실행하십시오.\n");
        _exit(1);
    }

    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) != 0) {
        fprintf(stderr, "FATAL: 격리 mount namespace 전파 차단 실패: %s\n", strerror(errno));
        _exit(1);
    }











    if (g_mkdir_with_parents("/run/netns", 0755) != 0 ||
        mount("tmpfs", "/run/netns", "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC,
              "mode=0755") != 0) {
        fprintf(stderr, "FATAL: 격리 /run/netns tmpfs 준비 실패: %s\n", strerror(errno));
        _exit(1);
    }











    static const char *const bpf_live_mounts[] = {
        "/sys/kernel/security", "/sys/fs/bpf", "/sys/fs/cgroup",
    };
    int bpf_live_fds[G_N_ELEMENTS(bpf_live_mounts)];
    for (guint i = 0; i < G_N_ELEMENTS(bpf_live_mounts); i++)
        bpf_live_fds[i] = bpf_live ? _clone_host_mount(bpf_live_mounts[i]) : -1;





    if (mount("sysfs", "/sys", "sysfs", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) != 0) {
        fprintf(stderr, "FATAL: 격리 netns의 sysfs 준비 실패: %s\n", strerror(errno));
        _exit(1);
    }




    if (shared_bridge_live &&
        mount("bpf", "/sys/fs/bpf", "bpf", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) != 0) {
        fprintf(stderr, "FATAL: 격리 TC 시험용 bpffs 준비 실패: %s\n", strerror(errno));
        _exit(1);
    }



    for (guint i = 0; bpf_live && i < G_N_ELEMENTS(bpf_live_mounts); i++)
        _attach_host_mount(bpf_live_fds[i], bpf_live_mounts[i]);


    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        fprintf(stderr,
                "FATAL: netns 격리 후 lo 설정용 소켓 생성 실패: %s\n",
                strerror(errno));
        _exit(1);
    }

    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, "lo", IFNAMSIZ - 1);

    if (ioctl(sock, SIOCGIFFLAGS, &ifr) != 0) {
        fprintf(stderr,
                "FATAL: lo 인터페이스 플래그 조회 실패: %s\n", strerror(errno));
        close(sock);
        _exit(1);
    }

    ifr.ifr_flags |= IFF_UP;                                       

    if (ioctl(sock, SIOCSIFFLAGS, &ifr) != 0) {
        fprintf(stderr,
                "FATAL: lo 인터페이스 UP 설정 실패: %s\n", strerror(errno));
        close(sock);
        _exit(1);
    }

    close(sock);
}

int main(int argc, char *argv[]) {
    _isolate_netns();                                                

                                                                        
                                                                   
                                                           
                                       
    g_setenv("PCV_CONFIG_PATH", "/nonexistent/pcv-test-isolated.conf", TRUE);

    g_test_init(&argc, &argv, NULL);

      
                                
                                                   
                       
       
    g_log_set_always_fatal(G_LOG_LEVEL_ERROR | G_LOG_FLAG_RECURSION);

                                       
    g_log_set_handler(NULL,
                      G_LOG_LEVEL_WARNING | G_LOG_FLAG_FATAL,
                      _test_log_handler, NULL);
                                                
    g_log_set_handler("circuit_breaker",
                      G_LOG_LEVEL_WARNING | G_LOG_FLAG_FATAL,
                      _test_log_handler, NULL);
    g_log_set_handler("restart_breaker",
                      G_LOG_LEVEL_WARNING | G_LOG_FLAG_FATAL,
                      _test_log_handler, NULL);
    g_log_set_handler("conn_pool",
                      G_LOG_LEVEL_WARNING | G_LOG_FLAG_FATAL,
                      _test_log_handler, NULL);

    test_validate_register();
    test_circuit_breaker_register();
    test_restart_breaker_register();                            
    test_self_healing_restart_register();                                          
    test_self_healing_anomaly_register();                                           
    test_cancellable_map_register();
    test_cpu_allocator_register();
    test_vm_start_pin_register();
    test_config_register();
    test_vm_signals_register();                               
    test_spawn_launcher_register();                                    
    test_jwt_register();                                 
    test_totp_register();                                    
    test_rbac_totp_register();                              
    test_rbac_logout_scope_register();
    test_network_register();                            
    test_network_qos_rules_register();
    test_network_guest_fw_register();
    test_vpc_model_register();                                 
    test_vpc_mgmt_guard_register();
    test_vpc_policy_register();                                 
    test_vpc_nic_filter_register();
    test_vpc_store_register();                                     
    test_vpc_fence_register();
    test_vpc_rbac_register();                                          
    test_security_group_register();                             
    test_sg_nft_builder_register();                       
    test_container_register();                          
    test_container_owner_scope_register();                                             
    test_privdrop_register();                         
    test_ovn_register();                           
    test_sriov_register();                                
    test_uring_register();                                    
    test_handler_params_register();                    
    test_validate_ext_register();                          
    test_vm_config_register();                     
    test_vm_clone_plan_register();                           
    test_disk_image_guard_register();
    test_alert_basic_register();                       
    test_alert_silence_register();                                             
    test_alert_dlq_register();                                            
    test_update_check_register();                                         
    test_backup_basic_register();                      
    test_replication_hostkey_register();
    test_lxc_basic_register();                            
    test_lxc_driver_register();
    test_lxc_ns_exec_register();
    test_lxc_unit_register();
    test_lxc_limits_register();
    test_container_health_register();
    test_lxc_mountinfo_register();
    test_lxc_userns_register();
    test_lxc_volume_guard_register();
    test_lxc_volume_mount_register();
    test_lxc_volume_detach_register();
    test_lxc_clone_register();
    test_resource_registry_register();
    test_rbac_tenant_register();
    test_resource_gate_register();
    test_vm_read_scope_register();
    test_vm_config_history_norm_register();
    test_vm_config_history_decide_register();
    test_vm_config_history_view_register();
    test_vm_config_history_store_register();
    test_vm_config_history_worker_register();
    test_vm_config_history_nudge_register();
    test_vm_config_history_handler_register();
    test_vm_read_filter_register();
    test_container_read_scope_register();
    test_vm_read_precheck_register();
    test_vm_owner_register();
    test_vm_owner_meta_register();
    test_resource_domain_refs_register();
    test_ws_basic_register();                              
    test_hotreload_register();                         
    test_txn_register();                              
    test_worker_pool_register();                            
    test_job_queue_register();                         
    test_job_scope_register();
    test_vm_state_register();                          
    test_log_register();                          
    test_conn_pool_register();                           
    test_virt_open_register();
    test_zfs_register();                                  
    test_zfs_exec_register();
    test_lio_register();                                                        
    test_iscsi_register();                                                        
    test_vm_manager_register();                                  
    test_rest_middleware_register();                       
    test_rest_body_limit_register();
    test_rest_auth_register();                                          
    test_rpc_utils_register();                                
    test_rpc_completion_register();                              
    test_hw_ids_register();
    test_host_device_scan_register();
    test_host_device_view_register();
    test_host_hardware_inventory_register();
    test_monitor_arp_register();
    test_rpc_parse_guarded_register();                                  
    test_drain_register();                                         
    test_ai_agent_register();                                  
    test_prometheus_register();                                
    test_plugin_register();                                   
    test_snapshot_rollback_register();                     
    test_ova_import_xml_register();
    test_bootstrap_register();                                   
    test_bootstrap_rpc_registration_register();                                  
    test_security_event_register();                                           
    test_security_store_register();                                            
    test_security_policy_register();                                     
    test_security_event_bounds_register();
    test_security_actions_register();                                          
    test_hids_file_integrity_register();                                      
    test_vm_iface_register();                                                
    test_vm_vnet_cache_register();                       
    test_tenant_overlay_register();                                                       
    test_tls_autogen_register();                                                    
    test_rest_transport_register();                                   
    test_rest_public_render_register();
    test_rest_client_identity_register();                          
    test_rest_exposure_register();
    test_bpf_manifest_register();                                         
    test_bpf_integration_register();                                                            
    test_lsm_mounts_register();
    test_shared_bridge_integration_register();                                         
    test_qos_register();                                                             
    test_qos_chaos_register();                                                                  
    test_qos_integration_register();                                                           
    test_trace_register();                                                                 
    test_trace_integration_register();                                                             
    test_telemetry_reconnect_guard_register();
    test_virt_listener_guard_register();
    test_suricata_register();                                                               
    test_suricata_ips_register();                                            
    test_suricata_ips_rules_register();                                                        
    test_suricata_integration_register();                                                                             
    test_undefine_debounce_register();                                          
    test_secure_register();                                                       
    test_vm_death_class_register();                                   
    test_cgroup_psi_register();                                              
    test_vm_diag_register();
    test_vm_diag_view_register();
    test_process_monitor_register();
    test_anomaly_autowatch_register();                                                   
    test_apikey_register();                                                 
    test_rbac_user_exists_register();                                  
    test_rbac_identity_register();
    test_rbac_login_enum_register();
    test_principal_names_register();
    test_rbac_names_register();
    test_auth_names_handler_register();
    test_rest_login_register();
    test_sec_consistency_register();
    test_pbkdf2_verify_register();                                        
    test_password_rotation_register();
    test_snapshot_fallback_register();
    test_handler_snapshot_verify_register();                                          
    test_handler_vm_batch_register();                                                    
    test_vm_batch_queue_register();
    test_snapshot_restart_policy_register();
    test_vm_delete_status_register();
    test_vm_delete_plan_register();
    test_hotplug_flags_register();                                                                              
    test_hotplug_nic_xml_register();                                                        
    test_hotplug_disk_xml_register();
    test_hotplug_usb_xml_register();
    test_vm_boot_autostart_register();
    test_vnc_port_xml_register();
    test_ws_send_register();
    test_audit_chain_register();                                                       
    test_webpush_crypto_register();                                                           
    test_webpush_register();                                                         
    test_guest_ip_register();
    test_rpc_singleflight_register();
    test_proc_state_register();
    test_guest_agent_exec_register();
    test_guest_exec_request_register();
    test_poll_async_register();
    test_rpc_offload_register();
    test_mainloop_guard_register();
    test_dpdk_pmd_register();
    test_dpdk_register();                                                   

    return g_test_run();
}
