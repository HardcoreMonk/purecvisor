                                                                                                
                                                                                                        
                                                                              
                                                              
                                     
                        
  
                                                      
  
                 
                                           
                                                        
  
         
                                                          
                                                           
  
             
                                                        
                                                                                  
                            
  
                                
  
        
                                  
                               
                            
                                  
                              
                           
                         
                                        
                             
                                
   

#include <glib.h>
#include "purecvisor/pcv_validate.h"

                                                            

static void test_vm_name_valid(void) {
    g_assert_true(pcv_validate_vm_name("myvm"));
    g_assert_true(pcv_validate_vm_name("vm-01"));
    g_assert_true(pcv_validate_vm_name("VM_test"));
    g_assert_true(pcv_validate_vm_name("a"));                      
}

static void test_vm_name_invalid(void) {
    g_assert_false(pcv_validate_vm_name(NULL));
    g_assert_false(pcv_validate_vm_name(""));                      
    g_assert_false(pcv_validate_vm_name("vm name"));            
    g_assert_false(pcv_validate_vm_name("vm/name"));             
    g_assert_false(pcv_validate_vm_name("vm;name"));              
    g_assert_false(pcv_validate_vm_name("../etc"));                
}

static void test_vm_name_boundary(void) {
                                    
    gchar *maxname = g_strnfill(PCV_MAX_VM_NAME, 'a');
    g_assert_true(pcv_validate_vm_name(maxname));
    g_free(maxname);

                                      
    gchar *overmax = g_strnfill(PCV_MAX_VM_NAME + 1, 'a');
    g_assert_false(pcv_validate_vm_name(overmax));
    g_free(overmax);
}

static void test_uuid_like_libvirt_forms(void) {
    g_assert_true(pcv_validate_is_uuid_like("8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b"));
    g_assert_true(pcv_validate_is_uuid_like("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b"));
    g_assert_true(pcv_validate_is_uuid_like("8C1F5A3E-2B4D-4E6F-9A0B-1C2D3E4F5A6B"));
    g_assert_true(pcv_validate_is_uuid_like("8c-1f-5a3e2b4d4e6f9a0b1c2d3e4f5a6b"));
    g_assert_true(pcv_validate_is_uuid_like("  8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b \n"));
    g_assert_true(pcv_validate_is_uuid_like("8c 1f 5a 3e 2b 4d 4e 6f 9a 0b 1c 2d 3e 4f 5a 6b"));
}

static void test_uuid_like_near_misses(void) {
    g_assert_false(pcv_validate_is_uuid_like(NULL));
    g_assert_false(pcv_validate_is_uuid_like(""));
    g_assert_false(pcv_validate_is_uuid_like("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6"));
    g_assert_false(pcv_validate_is_uuid_like("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b7"));
    g_assert_false(pcv_validate_is_uuid_like("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6g"));
    g_assert_false(pcv_validate_is_uuid_like("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b-a"));
    g_assert_false(pcv_validate_is_uuid_like("8c1-f5a3e2b4d4e6f9a0b1c2d3e4f5a6b"));
    g_assert_false(pcv_validate_is_uuid_like("web-01"));
}

static void test_new_vm_name_rejects_uuid_forms(void) {
    g_assert_false(pcv_validate_new_vm_name("8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b"));
    g_assert_false(pcv_validate_new_vm_name("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b"));
    g_assert_false(pcv_validate_new_vm_name("bad name!"));
    g_assert_false(pcv_validate_new_vm_name(NULL));
    g_assert_false(pcv_validate_new_vm_name("-web"));
    g_assert_false(pcv_validate_new_vm_name("--all"));
    g_assert_true(pcv_validate_vm_name("--all"));
    g_assert_true(pcv_validate_new_vm_name("web-01"));
    g_assert_true(pcv_validate_new_vm_name("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b-a"));

    g_assert_true(pcv_validate_vm_name("8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b"));
    g_assert_true(pcv_validate_vm_name("8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b"));
}

                                                            

static void test_snap_name_valid(void) {
    g_assert_true(pcv_validate_snap_name("snap-2025"));
    g_assert_true(pcv_validate_snap_name("SNAP_01"));
}

static void test_snap_name_invalid(void) {
    g_assert_false(pcv_validate_snap_name(NULL));
    g_assert_false(pcv_validate_snap_name("snap name"));          
}

                                                            

static void test_bridge_name_valid(void) {
    g_assert_true(pcv_validate_bridge_name("virbr0"));
    g_assert_true(pcv_validate_bridge_name("br-eth0"));
}

static void test_bridge_name_invalid(void) {
    g_assert_false(pcv_validate_bridge_name(NULL));
                                   
    gchar *over = g_strnfill(PCV_MAX_BRIDGE_NAME + 1, 'x');
    g_assert_false(pcv_validate_bridge_name(over));
    g_free(over);
}

                                                       

static void test_remote_host_valid(void) {
    g_assert_true(pcv_validate_remote_host("192.0.2.20"));
    g_assert_true(pcv_validate_remote_host("pcv-node-1"));
    g_assert_true(pcv_validate_remote_host("node-1.example.internal"));
}

static void test_remote_host_invalid(void) {
    g_assert_false(pcv_validate_remote_host(NULL));
    g_assert_false(pcv_validate_remote_host(""));
    g_assert_false(pcv_validate_remote_host("host name"));
    g_assert_false(pcv_validate_remote_host("host;id"));
    g_assert_false(pcv_validate_remote_host("host$(id)"));
    g_assert_false(pcv_validate_remote_host("-leadingdash"));
    g_assert_false(pcv_validate_remote_host(".leadingdot"));
    g_assert_false(pcv_validate_remote_host("trailingdot."));
}

static void test_ssh_user_valid(void) {
    g_assert_true(pcv_validate_ssh_user("pcvdev"));
    g_assert_true(pcv_validate_ssh_user("pcv-dev_1"));
    g_assert_true(pcv_validate_ssh_user("user.name"));
}

static void test_ssh_user_invalid(void) {
    g_assert_false(pcv_validate_ssh_user(NULL));
    g_assert_false(pcv_validate_ssh_user(""));
    g_assert_false(pcv_validate_ssh_user("-oProxyCommand"));
    g_assert_false(pcv_validate_ssh_user("user@host"));
    g_assert_false(pcv_validate_ssh_user("../root"));
    g_assert_false(pcv_validate_ssh_user("user;id"));
}

                                                            

static void test_iso_path_valid(void) {
    g_assert_true(pcv_validate_iso_path("/var/lib/images/ubuntu.iso"));
    g_assert_true(pcv_validate_iso_path("/tmp/test.iso"));
}

static void test_iso_path_invalid(void) {
    g_assert_false(pcv_validate_iso_path(NULL));
    g_assert_false(pcv_validate_iso_path("relative/path.iso"));           
    g_assert_false(pcv_validate_iso_path("/var/../../etc/passwd"));            
    g_assert_false(pcv_validate_iso_path(""));
}

                                                          

static void test_base_image_valid(void) {
    g_assert_true(pcv_validate_base_image_path("/var/lib/images/jammy.qcow2"));
    g_assert_true(pcv_validate_base_image_path("/pcvpool/images/base.img"));
    g_assert_true(pcv_validate_base_image_path("/tmp/cloud.raw"));
    g_assert_true(pcv_validate_base_image_path("/tmp/cloud.QCOW2"));              
}

static void test_base_image_invalid(void) {
    g_assert_false(pcv_validate_base_image_path(NULL));
    g_assert_false(pcv_validate_base_image_path(""));
    g_assert_false(pcv_validate_base_image_path("/etc/shadow"));                                
    g_assert_false(pcv_validate_base_image_path("relative/base.qcow2"));            
    g_assert_false(pcv_validate_base_image_path("/pcvpool/../../etc/shadow.img"));            
    g_assert_false(pcv_validate_base_image_path("/var/lib/images/base.iso"));                     
}

                                                        

static void test_memory_mb(void) {
    g_assert_true(pcv_validate_memory_mb(PCV_MIN_MEMORY_MB));               
    g_assert_true(pcv_validate_memory_mb(4096));                            
    g_assert_true(pcv_validate_memory_mb(PCV_MAX_MEMORY_MB));               
    g_assert_false(pcv_validate_memory_mb(PCV_MIN_MEMORY_MB - 1));          
    g_assert_false(pcv_validate_memory_mb(PCV_MAX_MEMORY_MB + 1));          
    g_assert_false(pcv_validate_memory_mb(0));
    g_assert_false(pcv_validate_memory_mb(-1));
}

static void test_vcpu(void) {
    g_assert_true(pcv_validate_vcpu(PCV_MIN_VCPU));
    g_assert_true(pcv_validate_vcpu(4));
    g_assert_true(pcv_validate_vcpu(PCV_MAX_VCPU));
    g_assert_false(pcv_validate_vcpu(0));
    g_assert_false(pcv_validate_vcpu(PCV_MAX_VCPU + 1));
    g_assert_false(pcv_validate_vcpu(-1));
}

static void test_disk_gb(void) {
    g_assert_true(pcv_validate_disk_gb(PCV_MIN_DISK_GB));
    g_assert_true(pcv_validate_disk_gb(100));
    g_assert_true(pcv_validate_disk_gb(PCV_MAX_DISK_GB));
    g_assert_false(pcv_validate_disk_gb(0));
    g_assert_false(pcv_validate_disk_gb(PCV_MAX_DISK_GB + 1));
}

                                                          

static void test_create_params_valid(void) {
    GError *err = NULL;
    gboolean ok = pcv_validate_vm_create_params(
        "myvm", 2, 2048, 20, NULL, NULL, &err);
    g_assert_true(ok);
    g_assert_null(err);
}

static void test_create_params_bad_name(void) {
    GError *err = NULL;
    gboolean ok = pcv_validate_vm_create_params(
        "bad name!", 2, 2048, 20, NULL, NULL, &err);
    g_assert_false(ok);
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_create_params_bad_vcpu(void) {
    GError *err = NULL;
    gboolean ok = pcv_validate_vm_create_params(
        "myvm", 0, 2048, 20, NULL, NULL, &err);
    g_assert_false(ok);
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_create_params_bad_mem(void) {
    GError *err = NULL;
    gboolean ok = pcv_validate_vm_create_params(
        "myvm", 2, 64, 20, NULL, NULL, &err);                          
    g_assert_false(ok);
    g_assert_nonnull(err);
    g_error_free(err);
}

                                                             

static void test_network_mode_tenant_unspecified(void) {
    GError *err = NULL;
                                                       
    g_assert_true(pcv_vm_validate_network_mode_tenant(NULL, NULL, &err));
    g_assert_null(err);
    g_assert_true(pcv_vm_validate_network_mode_tenant("", "", &err));
    g_assert_null(err);
}

static void test_network_mode_tenant_valid_modes(void) {
    GError *err = NULL;
    g_assert_true(pcv_vm_validate_network_mode_tenant("bridge", NULL, &err));
    g_assert_null(err);
    g_assert_true(pcv_vm_validate_network_mode_tenant("dpdk", NULL, &err));
    g_assert_null(err);
    g_assert_true(pcv_vm_validate_network_mode_tenant("sriov", NULL, &err));
    g_assert_null(err);
    g_assert_true(pcv_vm_validate_network_mode_tenant("tenant-overlay", "acme", &err));
    g_assert_null(err);
}

static void test_network_mode_tenant_invalid_mode(void) {
    GError *err = NULL;
    g_assert_false(pcv_vm_validate_network_mode_tenant("routed", NULL, &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_network_mode_tenant_overlay_without_tenant(void) {
    GError *err = NULL;
                                           
    g_assert_false(pcv_vm_validate_network_mode_tenant("tenant-overlay", NULL, &err));
    g_assert_nonnull(err);
    g_error_free(err);

    err = NULL;
    g_assert_false(pcv_vm_validate_network_mode_tenant("tenant-overlay", "", &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_network_mode_tenant_non_overlay_with_tenant(void) {
    GError *err = NULL;
                                                           
    g_assert_false(pcv_vm_validate_network_mode_tenant("bridge", "acme", &err));
    g_assert_nonnull(err);
    g_error_free(err);

    err = NULL;
                                   
    g_assert_false(pcv_vm_validate_network_mode_tenant(NULL, "acme", &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_network_mode_tenant_invalid_charset(void) {
    GError *err = NULL;
                                                     
    g_assert_false(pcv_vm_validate_network_mode_tenant("tenant-overlay", "acme corp", &err));
    g_assert_nonnull(err);
    g_error_free(err);

    err = NULL;
    g_assert_false(pcv_vm_validate_network_mode_tenant("tenant-overlay", "acme;rm -rf", &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

                                                            

static void test_container_image_valid(void) {
    g_assert_true(pcv_validate_container_image("ubuntu:22.04"));
    g_assert_true(pcv_validate_container_image("alpine:3.18"));
    g_assert_true(pcv_validate_container_image("debian:bookworm"));
}

static void test_container_image_invalid(void) {
    g_assert_false(pcv_validate_container_image(NULL));
    g_assert_false(pcv_validate_container_image("ubuntu"));                 
    g_assert_false(pcv_validate_container_image(":22.04"));                     
    g_assert_false(pcv_validate_container_image("Ubuntu:22.04"));          
}

                                                            

static void test_exec_cmd_valid(void) {
    g_assert_true(pcv_validate_exec_cmd("ls -la"));
    g_assert_true(pcv_validate_exec_cmd("/usr/bin/python3 script.py"));
}

static void test_exec_cmd_invalid(void) {
    g_assert_false(pcv_validate_exec_cmd(NULL));
    g_assert_false(pcv_validate_exec_cmd(""));
}

                                                          

static void test_iface_name_valid(void) {
    g_assert_true(pcv_validate_iface_name("eth0"));
    g_assert_true(pcv_validate_iface_name("eth0.100"));                   
    g_assert_true(pcv_validate_iface_name("..."));
    g_assert_true(pcv_validate_iface_name("br-lan"));
    g_assert_true(pcv_validate_iface_name("en_p0"));
    g_assert_true(pcv_validate_iface_name("a"));                     
                                          
    gchar *maxname = g_strnfill(PCV_MAX_IFACE_NAME, 'a');
    g_assert_true(pcv_validate_iface_name(maxname));
    g_free(maxname);
}

static void test_iface_name_invalid(void) {
    g_assert_false(pcv_validate_iface_name(NULL));
    g_assert_false(pcv_validate_iface_name(""));                      
    g_assert_false(pcv_validate_iface_name("-x"));                                        
    g_assert_false(pcv_validate_iface_name("eth0;rm"));                
    g_assert_false(pcv_validate_iface_name("eth 0"));              
    g_assert_false(pcv_validate_iface_name("."));
    g_assert_false(pcv_validate_iface_name(".."));
                                     
    gchar *over = g_strnfill(PCV_MAX_IFACE_NAME + 1, 'a');
    g_assert_false(pcv_validate_iface_name(over));
    g_free(over);
}

                                                            

static void test_mac_valid(void) {
    g_assert_true(pcv_validate_mac("52:54:00:00:00:01"));
    g_assert_true(pcv_validate_mac("AA:BB:CC:dd:ee:ff"));                   
}

static void test_mac_invalid(void) {
    g_assert_false(pcv_validate_mac(NULL));
    g_assert_false(pcv_validate_mac(""));
    g_assert_false(pcv_validate_mac("52:54:00:00:00"));                             
    g_assert_false(pcv_validate_mac("gg:54:00:00:00:01"));                    
    g_assert_false(pcv_validate_mac("52:54:00:00:00:01 vlan 4095"));           
    g_assert_false(pcv_validate_mac("52540000001"));                          
    g_assert_false(pcv_validate_mac("52-54-00-00-00-01"));                      
}

                                                          

static void test_ip_literal_valid(void) {
    g_assert_true(pcv_validate_ip_literal("10.0.0.1"));
    g_assert_true(pcv_validate_ip_literal("fd00::1"));
    g_assert_true(pcv_validate_ip_literal("255.255.255.255"));
    g_assert_true(pcv_validate_ip_literal("::1"));
}

static void test_ip_literal_invalid(void) {
    g_assert_false(pcv_validate_ip_literal(NULL));
    g_assert_false(pcv_validate_ip_literal(""));
    g_assert_false(pcv_validate_ip_literal("10.0.0.1/24"));                   
    g_assert_false(pcv_validate_ip_literal("10.0.0.256"));                 
    g_assert_false(pcv_validate_ip_literal("not-an-ip"));
}

                                                          

static void test_ipv6_prefix_valid(void) {
    g_assert_true(pcv_validate_ipv6_prefix("fd00:1::/64"));
    g_assert_true(pcv_validate_ipv6_prefix("::/0"));                        
    g_assert_true(pcv_validate_ipv6_prefix("fd00::1/128"));                   
}

static void test_ipv6_prefix_invalid(void) {
    g_assert_false(pcv_validate_ipv6_prefix(NULL));
    g_assert_false(pcv_validate_ipv6_prefix(""));
                                                   
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/64\ndhcp-script=/tmp/x"));
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/129"));              
    g_assert_false(pcv_validate_ipv6_prefix("fd00::"));                  
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/64 foo"));                
    g_assert_false(pcv_validate_ipv6_prefix("gg::/64"));                    
}

                                                            

static void test_l4_proto_valid(void) {
    g_assert_true(pcv_validate_l4_proto("tcp"));
    g_assert_true(pcv_validate_l4_proto("udp"));
    g_assert_true(pcv_validate_l4_proto("icmp"));
}

static void test_l4_proto_invalid(void) {
    g_assert_false(pcv_validate_l4_proto(NULL));
    g_assert_false(pcv_validate_l4_proto(""));
    g_assert_false(pcv_validate_l4_proto("TCP"));                    
    g_assert_false(pcv_validate_l4_proto("tcp; drop"));             
    g_assert_false(pcv_validate_l4_proto("sctp"));                   
}

                                                        

void test_validate_register(void) {
                 
    g_test_add_func("/validate/vm_name/valid",    test_vm_name_valid);
    g_test_add_func("/validate/vm_name/invalid",  test_vm_name_invalid);
    g_test_add_func("/validate/vm_name/boundary", test_vm_name_boundary);
    g_test_add_func("/validate/uuid_like/libvirt_forms", test_uuid_like_libvirt_forms);
    g_test_add_func("/validate/uuid_like/near_misses",   test_uuid_like_near_misses);
    g_test_add_func("/validate/new_vm_name/uuid_forms",  test_new_vm_name_rejects_uuid_forms);
                   
    g_test_add_func("/validate/snap_name/valid",   test_snap_name_valid);
    g_test_add_func("/validate/snap_name/invalid", test_snap_name_invalid);
                
    g_test_add_func("/validate/bridge/valid",   test_bridge_name_valid);
    g_test_add_func("/validate/bridge/invalid", test_bridge_name_invalid);
                                          
    g_test_add_func("/validate/remote_host/valid", test_remote_host_valid);
    g_test_add_func("/validate/remote_host/invalid", test_remote_host_invalid);
    g_test_add_func("/validate/ssh_user/valid", test_ssh_user_valid);
    g_test_add_func("/validate/ssh_user/invalid", test_ssh_user_invalid);
             
    g_test_add_func("/validate/iso_path/valid",   test_iso_path_valid);
    g_test_add_func("/validate/iso_path/invalid", test_iso_path_invalid);
    g_test_add_func("/validate/base_image/valid",   test_base_image_valid);
    g_test_add_func("/validate/base_image/invalid", test_base_image_invalid);
               
    g_test_add_func("/validate/memory_mb", test_memory_mb);
    g_test_add_func("/validate/vcpu",      test_vcpu);
    g_test_add_func("/validate/disk_gb",   test_disk_gb);
                       
    g_test_add_func("/validate/create_params/valid",    test_create_params_valid);
    g_test_add_func("/validate/create_params/bad_name", test_create_params_bad_name);
    g_test_add_func("/validate/create_params/bad_vcpu", test_create_params_bad_vcpu);
    g_test_add_func("/validate/create_params/bad_mem",  test_create_params_bad_mem);
                                                    
    g_test_add_func("/validate/network_mode_tenant/unspecified",
                     test_network_mode_tenant_unspecified);
    g_test_add_func("/validate/network_mode_tenant/valid_modes",
                     test_network_mode_tenant_valid_modes);
    g_test_add_func("/validate/network_mode_tenant/invalid_mode",
                     test_network_mode_tenant_invalid_mode);
    g_test_add_func("/validate/network_mode_tenant/overlay_without_tenant",
                     test_network_mode_tenant_overlay_without_tenant);
    g_test_add_func("/validate/network_mode_tenant/non_overlay_with_tenant",
                     test_network_mode_tenant_non_overlay_with_tenant);
    g_test_add_func("/validate/network_mode_tenant/invalid_charset",
                     test_network_mode_tenant_invalid_charset);
                   
    g_test_add_func("/validate/container_image/valid",   test_container_image_valid);
    g_test_add_func("/validate/container_image/invalid", test_container_image_invalid);
                  
    g_test_add_func("/validate/exec_cmd/valid",   test_exec_cmd_valid);
    g_test_add_func("/validate/exec_cmd/invalid", test_exec_cmd_invalid);
                                 
    g_test_add_func("/validate/iface_name/valid",   test_iface_name_valid);
    g_test_add_func("/validate/iface_name/invalid", test_iface_name_invalid);
             
    g_test_add_func("/validate/mac/valid",   test_mac_valid);
    g_test_add_func("/validate/mac/invalid", test_mac_invalid);
                    
    g_test_add_func("/validate/ip_literal/valid",   test_ip_literal_valid);
    g_test_add_func("/validate/ip_literal/invalid", test_ip_literal_invalid);
                                            
    g_test_add_func("/validate/ipv6_prefix/valid",   test_ipv6_prefix_valid);
    g_test_add_func("/validate/ipv6_prefix/invalid", test_ipv6_prefix_invalid);
                  
    g_test_add_func("/validate/l4_proto/valid",   test_l4_proto_valid);
    g_test_add_func("/validate/l4_proto/invalid", test_l4_proto_invalid);
}
