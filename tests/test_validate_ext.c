                                                                                              
                                                                                            
                                               
                                                          
                        
   
                            
                                                   
  
                                                    
  
                                                                                 
                                                           
  
                                          
  
                                              
  
                           
   

#include <glib.h>
#include <gio/gio.h>
#include "purecvisor/pcv_validate.h"
#include "utils/pcv_ssrf.h"

                                                                 
                                           
                                                                    

static void test_cidr_ipv4_valid(void) {
    g_assert_true(pcv_validate_cidr("10.0.0.0/8"));
    g_assert_true(pcv_validate_cidr("192.168.200.0/24"));
    g_assert_true(pcv_validate_cidr("172.16.0.0/12"));
    g_assert_true(pcv_validate_cidr("10.0.0.1/32"));                       
    g_assert_true(pcv_validate_cidr("0.0.0.0/0"));                   
}

static void test_cidr_ipv4_invalid(void) {
    g_assert_false(pcv_validate_cidr(NULL));
    g_assert_false(pcv_validate_cidr(""));
    g_assert_false(pcv_validate_cidr("10.0.0.0"));                      
    g_assert_false(pcv_validate_cidr("/24"));                        
    g_assert_false(pcv_validate_cidr("10.0.0.0/"));                         
    g_assert_false(pcv_validate_cidr("10.0.0.0/33"));                           
    g_assert_false(pcv_validate_cidr("10.0.0.0/-1"));                    
    g_assert_false(pcv_validate_cidr("999.999.999.999/24"));               
    g_assert_false(pcv_validate_cidr("10.0.0/24"));                  
    g_assert_false(pcv_validate_cidr("10.0.0.0.0/24"));              
}

static void test_cidr_ipv6_valid(void) {
    g_assert_true(pcv_validate_cidr("2001:db8::/32"));
    g_assert_true(pcv_validate_cidr("fe80::/10"));
    g_assert_true(pcv_validate_cidr("::1/128"));                        
    g_assert_true(pcv_validate_cidr("::/0"));                         
}

static void test_cidr_ipv6_invalid(void) {
    g_assert_false(pcv_validate_cidr("2001:db8::/129"));                         
    g_assert_false(pcv_validate_cidr("gggg::/32"));                        
}

                                                                 
                                           
                                                                    

static void test_pci_addr_valid(void) {
    g_assert_true(pcv_validate_pci_addr("0000:3b:00.0"));
    g_assert_true(pcv_validate_pci_addr("0000:00:00.0"));             
    g_assert_true(pcv_validate_pci_addr("ffff:ff:1f.7"));             
    g_assert_true(pcv_validate_pci_addr("0000:00:1f.0"));                 
}

static void test_pci_addr_invalid(void) {
    g_assert_false(pcv_validate_pci_addr(NULL));
    g_assert_false(pcv_validate_pci_addr(""));
    g_assert_false(pcv_validate_pci_addr("00:3b:00.0"));                                    
    g_assert_false(pcv_validate_pci_addr("0000:3B:00.0"));                                       
    g_assert_false(pcv_validate_pci_addr("0000:3b:20.0"));                    
    g_assert_false(pcv_validate_pci_addr("0000:3b:00.8"));                       
    g_assert_false(pcv_validate_pci_addr("../etc/passwd"));              
    g_assert_false(pcv_validate_pci_addr("0000:3b:00.0extra"));               
    g_assert_false(pcv_validate_pci_addr("not-a-pci-addr"));
}

                                                                 
                                                        
                                                                    

static void test_net_create_nat_valid(void) {
    GError *err = NULL;
    g_assert_true(pcv_validate_network_create_params(
        "pcvbr0", "nat", "10.0.0.1/24", NULL, NULL, NULL, &err));
    g_assert_null(err);
}

static void test_net_create_nat_no_cidr(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "nat", NULL, NULL, NULL, NULL, &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_net_create_bridge_valid(void) {
    GError *err = NULL;
    g_assert_true(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", "dedicated", "dedicated-uplink", &err));
    g_assert_null(err);
}

static void test_net_create_bridge_no_phys(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, NULL, "dedicated", "dedicated-uplink", &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_net_create_invalid_mode(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "invalid_mode", "10.0.0.1/24", NULL, NULL, NULL, &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_net_create_invalid_bridge_name(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        NULL, "nat", "10.0.0.1/24", NULL, NULL, NULL, &err));
    g_assert_nonnull(err);
    g_error_free(err);
}

static void test_net_create_reserved_bridge_name(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "host-baseline", "nat", "10.0.0.1/24", NULL, NULL, NULL, &err));
    g_assert_nonnull(err);
    g_assert_nonnull(g_strstr_len(err->message, -1, "reserved"));
    g_clear_error(&err);
}

static void test_net_create_null_mode_defaults_nat(void) {
    GError *err = NULL;
                                         
    g_assert_true(pcv_validate_network_create_params(
        "br0", NULL, "10.0.0.1/24", NULL, NULL, NULL, &err));
    g_assert_null(err);
}

static void test_net_create_isolated_valid(void) {
    GError *err = NULL;
    g_assert_true(pcv_validate_network_create_params(
        "isol0", "isolated", "192.168.100.1/24", NULL, NULL, NULL, &err));
    g_assert_null(err);
}

static void test_net_create_routed_valid(void) {
    GError *err = NULL;
    g_assert_true(pcv_validate_network_create_params(
        "rout0", "routed", "172.16.0.1/16", NULL, NULL, NULL, &err));
    g_assert_null(err);
}

static void test_net_create_bridge_requires_ack(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", "dedicated", NULL, &err));
    g_assert_nonnull(err);
    g_clear_error(&err);
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", "dedicated", "yes", &err));
    g_assert_nonnull(err);
    g_clear_error(&err);
}

static void test_net_create_bridge_rejects_cidr(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "bridge", "192.168.200.73/24", "enp42s0",
        "dedicated", "dedicated-uplink", &err));
    g_assert_nonnull(err);
    g_clear_error(&err);
}

static void test_net_create_bridge_shared_and_legacy(void) {
    GError *err = NULL;
    g_assert_true(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", "shared", "shared-uplink", &err));
    g_assert_no_error(err);
                                                                 
    g_assert_true(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", NULL, "dedicated-uplink", &err));
    g_assert_no_error(err);
}

static void test_net_create_bridge_rejects_uplink_ack_mismatch(void) {
    GError *err = NULL;
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", "shared", "dedicated-uplink", &err));
    g_assert_nonnull(err);
    g_clear_error(&err);
    g_assert_false(pcv_validate_network_create_params(
        "pcvbr0", "bridge", NULL, "enp42s0", "dedicated", "shared-uplink", &err));
    g_assert_nonnull(err);
    g_clear_error(&err);
}

                                                                 
                                             
                                                                    

static void test_private_cidr_valid(void) {
    g_assert_true(pcv_validate_private_cidr("10.0.0.0/8"));
    g_assert_true(pcv_validate_private_cidr("172.16.0.0/12"));
    g_assert_true(pcv_validate_private_cidr("192.168.200.0/24"));
}

static void test_private_cidr_invalid(void) {
                       
    g_assert_false(pcv_validate_private_cidr("8.8.8.0/24"));
    g_assert_false(pcv_validate_private_cidr("1.1.1.0/24"));
                      
    g_assert_false(pcv_validate_private_cidr(NULL));
    g_assert_false(pcv_validate_private_cidr(""));
}

                                                                 
                                          
                                                                    

static void test_port_valid(void) {
    g_assert_true(pcv_validate_port(80));
    g_assert_true(pcv_validate_port(443));
    g_assert_true(pcv_validate_port(1));                
    g_assert_true(pcv_validate_port(65535));            
}

static void test_port_invalid(void) {
    g_assert_false(pcv_validate_port(0));                      
    g_assert_false(pcv_validate_port(65536));             
    g_assert_false(pcv_validate_port(-1));             
}

                                                                 
                                                            
                                                                    

static void test_disk_size_gb_valid(void) {
    g_assert_true(pcv_validate_disk_size_gb(1));              
    g_assert_true(pcv_validate_disk_size_gb(100));
    g_assert_true(pcv_validate_disk_size_gb(2048));           
}

static void test_disk_size_gb_invalid(void) {
    g_assert_false(pcv_validate_disk_size_gb(0));               
    g_assert_false(pcv_validate_disk_size_gb(-1));           
    g_assert_false(pcv_validate_disk_size_gb(2049));                
}

                                                                 
                                             
                                                                    

static void test_zvol_name_valid(void) {
    g_assert_true(pcv_validate_zvol_name("pcvpool"));
    g_assert_true(pcv_validate_zvol_name("pcvpool.vms.web01"));           
    g_assert_true(pcv_validate_zvol_name("a"));                            
    g_assert_true(pcv_validate_zvol_name("vol-001_test"));                        
}

static void test_zvol_name_invalid(void) {
    g_assert_false(pcv_validate_zvol_name(NULL));
    g_assert_false(pcv_validate_zvol_name(""));                         
    g_assert_false(pcv_validate_zvol_name("pool/../escape"));                 
    g_assert_false(pcv_validate_zvol_name("_leadunder"));                      
    g_assert_false(pcv_validate_zvol_name(".dotstart"));                    
}

                                                                 
     
                                                                    

static void test_password_complexity_length_boundary(void) {
    const gchar *reason = NULL;
    g_assert_false(pcv_validate_password_complexity(NULL, &reason));
    g_assert_cmpstr(reason, ==, "Password is required");
    reason = NULL;
    g_assert_false(pcv_validate_password_complexity("", &reason));
    g_assert_nonnull(strstr(reason, "at least 12"));

    reason = NULL;
    g_assert_false(pcv_validate_password_complexity("Abcdefgh1!x", &reason));
    g_assert_nonnull(strstr(reason, "at least 12"));
    g_assert_true(pcv_validate_password_complexity("Abcdefgh1!xy", NULL));
    g_assert_true(pcv_validate_password_complexity("Abcdefghij12", NULL));
}

static void test_password_complexity_class_boundary(void) {
    const gchar *reason = NULL;

    g_assert_false(pcv_validate_password_complexity("abcdefghijklmnop", &reason));
    g_assert_nonnull(strstr(reason, "3 of 4"));
    g_assert_false(pcv_validate_password_complexity("abcdefgh12345678", NULL));
    g_assert_false(pcv_validate_password_complexity("ABCDEFGH!@#$%^&*", NULL));

    g_assert_true(pcv_validate_password_complexity("abcdEFGH1234", NULL));
    g_assert_true(pcv_validate_password_complexity("abcdEFGH!@#$", NULL));
    g_assert_true(pcv_validate_password_complexity("abcd1234!@#$", NULL));
    g_assert_true(pcv_validate_password_complexity("ABCD1234!@#$", NULL));
}

static void test_password_complexity_special_class_edges(void) {

    g_assert_true(pcv_validate_password_complexity("abcdefghijK!", NULL));
    g_assert_true(pcv_validate_password_complexity("abcdefghijK~", NULL));
    g_assert_false(pcv_validate_password_complexity("abcdefghij K", NULL));
    g_assert_false(pcv_validate_password_complexity("abcdefghijK\x7f", NULL));
    g_assert_false(pcv_validate_password_complexity("abcdefghijK\xc3\xa9", NULL));
    g_assert_false(pcv_validate_password_complexity("abcdefghijK\t", NULL));
}

static void assert_url_blocked(const gchar *url, gint code) {
    g_autoptr(GError) error = NULL;
    g_assert_false(pcv_url_target_allowed(url, &error));
    g_assert_error(error, G_IO_ERROR, code);
}

static void assert_url_allowed(const gchar *url) {
    g_autoptr(GError) error = NULL;
    gboolean ok = pcv_url_target_allowed(url, &error);
    g_assert_no_error(error);
    g_assert_true(ok);
}

static void test_url_target_rejects_unusable_input(void) {
    assert_url_blocked(NULL, G_IO_ERROR_INVALID_ARGUMENT);
    assert_url_blocked("", G_IO_ERROR_INVALID_ARGUMENT);
    assert_url_blocked("169.254.169.254/latest", G_IO_ERROR_INVALID_ARGUMENT);
    assert_url_blocked("http:///latest", G_IO_ERROR_INVALID_ARGUMENT);
    g_assert_false(pcv_url_target_allowed("http://169.254.169.254/", NULL));
}

static void test_url_target_link_local_v4_boundary(void) {

    assert_url_blocked("http://169.254.169.254/latest/meta-data/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("http://169.254.0.0/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("https://169.254.255.255:8443/x", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_allowed("http://169.253.255.255/");
    assert_url_allowed("http://169.255.0.0/");
}

static void test_url_target_encoded_v4_is_normalized(void) {

    assert_url_blocked("http://2852039166/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("http://0xA9FEA9FE/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("http://0251.0376.0251.0376/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("http://169.254.43518/", G_IO_ERROR_PERMISSION_DENIED);
}

static void test_url_target_allows_loopback_and_private(void) {

    assert_url_allowed("http://127.0.0.1:11434/api/generate");
    assert_url_allowed("http://[::1]/");
    assert_url_allowed("http://10.0.0.1/hook");
    assert_url_allowed("http://172.16.0.1/");
    assert_url_allowed("http://10.168.1.1/");
    assert_url_allowed("https://8.8.8.8/");
}

static void test_url_target_v6_link_local_and_mapped(void) {

    assert_url_blocked("http://[fe80::1]/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("http://[febf:ffff::1]/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_allowed("http://[fec0::1]/");
    assert_url_allowed("http://[fe7f:ffff::1]/");
    assert_url_blocked("http://[::ffff:169.254.169.254]/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_blocked("http://[::ffff:a9fe:a9fe]/", G_IO_ERROR_PERMISSION_DENIED);
    assert_url_allowed("http://[::ffff:10.0.0.1]/");
}

void test_validate_ext_register(void) {
              
    g_test_add_func("/validate_ext/cidr/ipv4_valid",   test_cidr_ipv4_valid);
    g_test_add_func("/validate_ext/cidr/ipv4_invalid", test_cidr_ipv4_invalid);
    g_test_add_func("/validate_ext/cidr/ipv6_valid",   test_cidr_ipv6_valid);
    g_test_add_func("/validate_ext/cidr/ipv6_invalid", test_cidr_ipv6_invalid);

                
    g_test_add_func("/validate_ext/pci_addr/valid",   test_pci_addr_valid);
    g_test_add_func("/validate_ext/pci_addr/invalid", test_pci_addr_invalid);

                 
    g_test_add_func("/validate_ext/net_create/nat_valid",          test_net_create_nat_valid);
    g_test_add_func("/validate_ext/net_create/nat_no_cidr",        test_net_create_nat_no_cidr);
    g_test_add_func("/validate_ext/net_create/bridge_valid",       test_net_create_bridge_valid);
    g_test_add_func("/validate_ext/net_create/bridge_no_phys",     test_net_create_bridge_no_phys);
    g_test_add_func("/validate_ext/net_create/invalid_mode",       test_net_create_invalid_mode);
    g_test_add_func("/validate_ext/net_create/invalid_bridge_name",test_net_create_invalid_bridge_name);
    g_test_add_func("/validate_ext/net_create/reserved_bridge_name",test_net_create_reserved_bridge_name);
    g_test_add_func("/validate_ext/net_create/null_mode_nat",      test_net_create_null_mode_defaults_nat);
    g_test_add_func("/validate_ext/net_create/isolated_valid",     test_net_create_isolated_valid);
    g_test_add_func("/validate_ext/net_create/routed_valid",       test_net_create_routed_valid);
    g_test_add_func("/validate_ext/net_create/bridge_requires_ack",test_net_create_bridge_requires_ack);
    g_test_add_func("/validate_ext/net_create/bridge_rejects_cidr",test_net_create_bridge_rejects_cidr);
    g_test_add_func("/validate_ext/net_create/bridge_shared_legacy",test_net_create_bridge_shared_and_legacy);
    g_test_add_func("/validate_ext/net_create/bridge_ack_mismatch",test_net_create_bridge_rejects_uplink_ack_mismatch);

                 
    g_test_add_func("/validate_ext/private_cidr/valid",   test_private_cidr_valid);
    g_test_add_func("/validate_ext/private_cidr/invalid", test_private_cidr_invalid);

            
    g_test_add_func("/validate_ext/port/valid",   test_port_valid);
    g_test_add_func("/validate_ext/port/invalid", test_port_invalid);

                
    g_test_add_func("/validate_ext/disk_size_gb/valid",   test_disk_size_gb_valid);
    g_test_add_func("/validate_ext/disk_size_gb/invalid", test_disk_size_gb_invalid);

                 
    g_test_add_func("/validate_ext/zvol_name/valid",   test_zvol_name_valid);
    g_test_add_func("/validate_ext/zvol_name/invalid", test_zvol_name_invalid);

    g_test_add_func("/validate_ext/password_complexity/length_boundary", test_password_complexity_length_boundary);
    g_test_add_func("/validate_ext/password_complexity/class_boundary",  test_password_complexity_class_boundary);
    g_test_add_func("/validate_ext/password_complexity/special_edges",   test_password_complexity_special_class_edges);

    g_test_add_func("/validate_ext/url_target/unusable_input",     test_url_target_rejects_unusable_input);
    g_test_add_func("/validate_ext/url_target/link_local_v4",      test_url_target_link_local_v4_boundary);
    g_test_add_func("/validate_ext/url_target/encoded_v4",         test_url_target_encoded_v4_is_normalized);
    g_test_add_func("/validate_ext/url_target/loopback_private",   test_url_target_allows_loopback_and_private);
    g_test_add_func("/validate_ext/url_target/v6_and_mapped",      test_url_target_v6_link_local_and_mapped);
}
