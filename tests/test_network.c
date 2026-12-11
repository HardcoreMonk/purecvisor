                                                                                       
                                                                                       
                                                      
                                                         
                                
                       
  
                                                  
  
                 
                                                                
                                             
                                         
  
                                     
  
                                      
   

#include <glib.h>
#include <glib/gstdio.h>                                                    
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "purecvisor/pcv_validate.h"
#include "modules/network/network_firewall_host.h"
#include "modules/network/network_manager.h"                     
#include "modules/network/network_record.h"
#include "modules/network/nm_uplink.h"
#include "modules/network/iface_guard.h"
#include "utils/pcv_spawn.h"                                                            
#include <json-glib/json-glib.h>
#include "modules/dispatcher/rpc_utils.h"

void pcv_test_uds_response_reset(void);
const gchar *pcv_test_last_uds_response(void);

                                                            

static void test_bridge_name_valid(void) {
    g_assert_true(pcv_validate_bridge_name("pcvbr0"));
    g_assert_true(pcv_validate_bridge_name("br-lan"));
    g_assert_true(pcv_validate_bridge_name("virbr0"));
    g_assert_true(pcv_validate_bridge_name("a"));
}

static void test_bridge_name_invalid(void) {
    g_assert_false(pcv_validate_bridge_name(NULL));
    g_assert_false(pcv_validate_bridge_name(""));
    g_assert_false(pcv_validate_bridge_name("br name"));                  
    g_assert_false(pcv_validate_bridge_name("br;inject"));                    
    g_assert_false(pcv_validate_bridge_name("../etc"));                            
}

static void test_bridge_name_boundary(void) {
                                  
    gchar buf[32];
    memset(buf, 'a', PCV_MAX_BRIDGE_NAME);
    buf[PCV_MAX_BRIDGE_NAME] = '\0';
    g_assert_true(pcv_validate_bridge_name(buf));

                           
    buf[PCV_MAX_BRIDGE_NAME] = 'x';
    buf[PCV_MAX_BRIDGE_NAME + 1] = '\0';
    g_assert_false(pcv_validate_bridge_name(buf));
}

                                                     

static void test_network_mode_strings(void) {
                                        
    g_assert_true(pcv_validate_bridge_name("nat"));
    g_assert_true(pcv_validate_bridge_name("isolated"));
    g_assert_true(pcv_validate_bridge_name("routed"));
    g_assert_true(pcv_validate_bridge_name("bridge"));
}

                                                                   
  
                                                                           
                                                     
                                                      
                                                   
static void test_ipv6_prefix_valid(void) {
    g_assert_true(pcv_validate_ipv6_prefix("fd00::/64"));
    g_assert_true(pcv_validate_ipv6_prefix("fd00:1::/64"));
    g_assert_true(pcv_validate_ipv6_prefix("2001:db8::/48"));
}

static void test_ipv6_prefix_injection(void) {
                                                          
                                                       
                             
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/64\ndhcp-script=/etc/x/64"));
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/64\ndhcp-script=/x"));
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/64 dhcp-script=/x"));             
    g_assert_false(pcv_validate_ipv6_prefix("fd00::/64;evil"));                         
    g_assert_false(pcv_validate_ipv6_prefix("gg00::/64"));                              
    g_assert_false(pcv_validate_ipv6_prefix("fd00::"));                                 
    g_assert_false(pcv_validate_ipv6_prefix(""));
    g_assert_false(pcv_validate_ipv6_prefix(NULL));
}

                                                                   
                                                                  
                                 
static void test_mode_set_cidr_validation(void) {
    g_assert_true(pcv_validate_private_cidr("10.10.10.1/24"));
    g_assert_true(pcv_validate_private_cidr("192.168.0.1/24"));
    g_assert_false(pcv_validate_private_cidr("0.0.0.0/0"));                              
    g_assert_false(pcv_validate_private_cidr("8.8.8.8/24"));                          
    g_assert_false(pcv_validate_private_cidr("10.0.0.0/24; nft flush ruleset"));
    g_assert_false(pcv_validate_private_cidr(NULL));
}

                                                                      
                                                         
                                                        
static void test_bridge_name_pkill_traversal(void) {
    g_assert_false(pcv_validate_bridge_name("../../etc/passwd"));
    g_assert_false(pcv_validate_bridge_name("br/../x"));
    g_assert_false(pcv_validate_bridge_name("br0/../../root"));
    g_assert_false(pcv_validate_bridge_name("br0\nx"));                                 
    g_assert_true(pcv_validate_bridge_name("pcvbr0"));
}

                                                                     
                                                  
static void test_v11_iface_ip_vm_validation(void) {
                                                
    g_assert_true(pcv_validate_iface_name("eth0.100"));                   
    g_assert_true(pcv_validate_iface_name("vnet0"));
    g_assert_false(pcv_validate_iface_name("-eth0"));                            
    g_assert_false(pcv_validate_iface_name("eth0;rm"));
    g_assert_false(pcv_validate_iface_name(NULL));

                                                     
    g_assert_true(pcv_validate_ip_literal("192.0.2.1"));
    g_assert_true(pcv_validate_ip_literal("fd00::1"));
    g_assert_false(pcv_validate_ip_literal("10.0.0.0/24"));                        
    g_assert_false(pcv_validate_ip_literal("1.2.3.4; evil"));

                                                          
    g_assert_true(pcv_validate_vm_name("web-01"));
    g_assert_false(pcv_validate_vm_name("vm; rm -rf /"));
    g_assert_false(pcv_validate_vm_name("../vm"));
}

                                                              
                                                           
                                                    
                                                     
                                                               
static void test_firewall_teardown_token_match(void) {
    const gchar *bridge = "br0";
    gchar *needle = g_strdup_printf("\"%s\"", bridge);                        

                                                   
    const gchar *line_self  = "iifname \"br0\" accept # handle 5";
    const gchar *line_other = "iifname \"br0x\" accept # handle 9";

    g_assert_nonnull(strstr(line_self, needle));                   
    g_assert_null(strstr(line_other, needle));                                 

                                                     
    g_assert_nonnull(strstr(line_other, bridge));

    g_free(needle);
}

                                                      
  
                                                         
                                                   
                                           
                                              
                                        
static void test_n8_bridge_mtu_read(void) {
    gchar *base = g_dir_make_tmp("pcv_mtu_XXXXXX", NULL);
    g_assert_nonnull(base);
    gchar *brdir = g_build_filename(base, "pcvbr0", NULL);
    g_assert_cmpint(g_mkdir_with_parents(brdir, 0700), ==, 0);
    gchar *mtu_path = g_build_filename(brdir, "mtu", NULL);

                     
    g_assert_true(g_file_set_contents(mtu_path, "9000\n", -1, NULL));
    g_assert_cmpint(pcv_bridge_mtu_read("pcvbr0", base), ==, 9000);

                                                    
    g_assert_true(g_file_set_contents(mtu_path, "1500\n", -1, NULL));
    g_assert_cmpint(pcv_bridge_mtu_read("pcvbr0", base), ==, 1500);

                               
    g_assert_true(g_file_set_contents(mtu_path, "67\n", -1, NULL));
    g_assert_cmpint(pcv_bridge_mtu_read("pcvbr0", base), ==, 0);
    g_assert_true(g_file_set_contents(mtu_path, "9217\n", -1, NULL));
    g_assert_cmpint(pcv_bridge_mtu_read("pcvbr0", base), ==, 0);

                  
    g_assert_true(g_file_set_contents(mtu_path, "garbage\n", -1, NULL));
    g_assert_cmpint(pcv_bridge_mtu_read("pcvbr0", base), ==, 0);

                       
    g_assert_cmpint(pcv_bridge_mtu_read("nosuchbr", base), ==, 0);

                                              
    g_assert_cmpint(pcv_bridge_mtu_read(NULL, base), ==, 0);
    g_assert_cmpint(pcv_bridge_mtu_read("", base), ==, 0);
    g_assert_cmpint(pcv_bridge_mtu_read("../etc", base), ==, 0);

    g_unlink(mtu_path); g_rmdir(brdir); g_rmdir(base);
    g_free(mtu_path); g_free(brdir); g_free(base);
}

                                                                        

static void _pb_write(const gchar *path, const gchar *value)
{
    g_assert_true(g_file_set_contents(path, value, -1, NULL));
}

static void _pb_fixture_create(const gchar *sysroot,
                               const gchar *procroot,
                               const gchar *iface)
{
    gchar *ifdir = g_build_filename(sysroot, iface, NULL);
    gchar *device = g_build_filename(ifdir, "device", NULL);
    gchar *netdir = g_build_filename(procroot, "net", NULL);
    g_assert_cmpint(g_mkdir_with_parents(device, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(netdir, 0700), ==, 0);
    gchar *type = g_build_filename(ifdir, "type", NULL);
    gchar *flags = g_build_filename(ifdir, "flags", NULL);
    gchar *mtu = g_build_filename(ifdir, "mtu", NULL);
    gchar *address = g_build_filename(ifdir, "address", NULL);
    gchar *route4 = g_build_filename(netdir, "route", NULL);
    gchar *route6 = g_build_filename(netdir, "ipv6_route", NULL);
    _pb_write(type, "1\n");
    _pb_write(flags, "0x1\n");
    _pb_write(mtu, "1500\n");
    _pb_write(address, "02:44:00:00:00:01\n");
    _pb_write(route4, "Iface\tDestination\tGateway\tFlags\n");
    _pb_write(route6, "");
    g_free(route6); g_free(route4); g_free(address); g_free(mtu); g_free(flags); g_free(type);
    g_free(netdir); g_free(device); g_free(ifdir);
}

static void _pb_remove_tree(const gchar *path)
{
    GDir *dir = g_dir_open(path, 0, NULL);
    if (dir) {
        const gchar *name = NULL;
        while ((name = g_dir_read_name(dir)) != NULL) {
            gchar *child = g_build_filename(path, name, NULL);
            if (g_file_test(child, G_FILE_TEST_IS_DIR)) _pb_remove_tree(child);
            else g_remove(child);
            g_free(child);
        }
        g_dir_close(dir);
    }
    g_rmdir(path);
}

static void test_physical_preflight_safe_and_default_route(void)
{
    gchar *base = g_dir_make_tmp("pcv-physical-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");

    GError *error = NULL;
    gboolean was_up = FALSE;
    g_assert_true(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, &was_up, &error));
    g_assert_no_error(error);
    g_assert_true(was_up);

    gchar *route = g_build_filename(procroot, "net", "route", NULL);
    _pb_write(route,
        "Iface\tDestination\tGateway\tFlags\n"
        "enptest0\t00000000\t0100000A\t0003\n");
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, &was_up, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "default route"));
    g_clear_error(&error);

    g_free(route);
    _pb_remove_tree(base);
    g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_preflight_rejects_master_and_uncertain(void)
{
    gchar *base = g_dir_make_tmp("pcv-physical-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    gchar *master = g_build_filename(sysroot, "enptest0", "master", NULL);
    g_assert_cmpint(symlink("../../pcvbr9", master), ==, 0);

    GError *error = NULL;
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "master"));
    g_clear_error(&error);
    g_remove(master);

    gchar *route6 = g_build_filename(procroot, "net", "ipv6_route", NULL);
    g_remove(route6);                                
    g_assert_true(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_no_error(error);

    g_assert_cmpint(g_mkdir(route6, 0700), ==, 0);
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    g_assert_cmpint(g_rmdir(route6), ==, 0);
    _pb_write(route6, "");

    gchar *route4 = g_build_filename(procroot, "net", "route", NULL);
    g_remove(route4);
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);

    g_free(route4); g_free(route6); g_free(master);
    _pb_remove_tree(base);
    g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_preflight_rejects_stacked_upper(void)
{
    gchar *base = g_dir_make_tmp("pcv-physical-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    gchar *upper = g_build_filename(sysroot, "enptest0", "upper_enptest0.10", NULL);
    g_assert_cmpint(symlink("../enptest0.10", upper), ==, 0);

    GError *error = NULL;
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "enptest0.10"));
    g_clear_error(&error);
    g_remove(upper);

    gchar *own = g_build_filename(sysroot, "enptest0", "upper_pcvbr7", NULL);
    g_assert_cmpint(symlink("../pcvbr7", own), ==, 0);
    g_assert_true(pcv_iface_guard_check_dedicated(
        "enptest0", "pcvbr7", sysroot, procroot, NULL, &error));
    g_assert_no_error(error);
    g_assert_false(pcv_iface_guard_check_dedicated(
        "enptest0", NULL, sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    g_remove(own);

    g_free(own); g_free(upper);
    _pb_remove_tree(base);
    g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_preflight_rejects_wireless_ipv6_and_loopback(void)
{
    gchar *base = g_dir_make_tmp("pcv-physical-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    gchar *wireless = g_build_filename(sysroot, "enptest0", "wireless", NULL);
    g_assert_cmpint(g_mkdir(wireless, 0700), ==, 0);

    GError *error = NULL;
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "wireless"));
    g_clear_error(&error);
    g_rmdir(wireless);

    gchar *bonding = g_build_filename(sysroot, "enptest0", "bonding", NULL);
    g_assert_cmpint(g_mkdir(bonding, 0700), ==, 0);
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "bonded"));
    g_clear_error(&error);
    g_rmdir(bonding);

    gchar *vlan_dir = g_build_filename(procroot, "net", "vlan", NULL);
    g_assert_cmpint(g_mkdir_with_parents(vlan_dir, 0700), ==, 0);
    gchar *vlan = g_build_filename(vlan_dir, "enptest0", NULL);
    _pb_write(vlan, "enptest0 VID: 100\n");
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "VLAN"));
    g_clear_error(&error);
    g_remove(vlan);

    gchar *route6 = g_build_filename(procroot, "net", "ipv6_route", NULL);
    _pb_write(route6,
        "00000000000000000000000000000000 00 "
        "00000000000000000000000000000000 00 "
        "00000000000000000000000000000000 00000000 00000000 00000000 "
        "00000000 enptest0\n");
    g_assert_false(pcv_network_iface_preflight_dedicated(
        "enptest0", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "IPv6 default route"));
    g_clear_error(&error);

    g_assert_false(pcv_network_iface_preflight_dedicated(
        "lo", sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "non-loopback"));
    g_clear_error(&error);

    g_free(vlan); g_free(vlan_dir); g_free(bonding); g_free(route6); g_free(wireless);
    _pb_remove_tree(base);
    g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_address_facts_fail_closed(void)
{
    GError *error = NULL;
    g_assert_true(pcv_network_iface_address_facts_dedicated(
        "enptest0", TRUE, FALSE, FALSE, &error));
    g_assert_no_error(error);

    g_assert_false(pcv_network_iface_address_facts_dedicated(
        "enptest0", TRUE, TRUE, FALSE, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "IPv4"));
    g_clear_error(&error);

    g_assert_false(pcv_network_iface_address_facts_dedicated(
        "enptest0", TRUE, FALSE, TRUE, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "IPv6"));
    g_clear_error(&error);

    g_assert_false(pcv_network_iface_address_facts_dedicated(
        "enptest0", FALSE, FALSE, FALSE, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "cannot inspect"));
    g_clear_error(&error);
}

static void test_shared_preflight_and_address_facts(void)
{
    gchar *base = g_dir_make_tmp("pcv-shared-preflight-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    PcvSharedIfaceFacts facts = {0};
    GError *error = NULL;
    g_assert_true(pcv_network_iface_preflight_shared(
        "enptest0", sysroot, procroot, &facts, &error));
    g_assert_no_error(error);
    g_assert_cmpstr(facts.mac, ==, "02:44:00:00:00:01");
    g_assert_cmpint(facts.mtu, ==, 1500);
    g_assert_true(facts.was_up);
    g_assert_false(facts.promisc_was_on);

    g_assert_true(pcv_network_iface_address_facts_shared(
        "enptest0", TRUE, TRUE, FALSE, &error));
    g_assert_no_error(error);
    g_assert_false(pcv_network_iface_address_facts_shared(
        "enptest0", TRUE, FALSE, FALSE, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    g_assert_false(pcv_network_iface_address_facts_shared(
        "enptest0", FALSE, FALSE, FALSE, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);

    _pb_remove_tree(base);
    g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_state_atomic_file(void)
{
    gchar *base = g_dir_make_tmp("pcv-physical-state-XXXXXX", NULL);
    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(
        base, "pcvbr0", "enptest0", 9000, TRUE, &error));
    g_assert_no_error(error);
    gchar *path = g_build_filename(base, "pcvbr0.json", NULL);
    gchar *contents = NULL;
    g_assert_true(g_file_get_contents(path, &contents, NULL, &error));
    g_assert_no_error(error);
    g_assert_nonnull(strstr(contents, "\"physical_if\":\"enptest0\""));
    g_assert_nonnull(strstr(contents, "\"schema_version\":2"));
    g_assert_nonnull(strstr(contents, "\"uplink_mode\":\"dedicated\""));
    g_assert_nonnull(strstr(contents, "\"mtu\":9000"));
    struct stat st = {0};
    g_assert_cmpint(g_stat(path, &st), ==, 0);
    g_assert_cmpint(st.st_mode & 0777, ==, 0600);
    g_free(contents);
    g_remove(path); g_rmdir(base);
    g_free(path); g_free(base);
}

static gchar *_pb_mock_ip(const gchar *base, const gchar *log_path)
{
    gchar *bin = g_build_filename(base, "bin", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bin, 0700), ==, 0);
    gchar *ip = g_build_filename(bin, "ip", NULL);
    gchar *quoted_log = g_shell_quote(log_path);
    gchar *body = g_strdup_printf(
        "#!/bin/sh\nprintf '%%s\\n' \"$*\" >> %s\nexit 0\n", quoted_log);
    _pb_write(ip, body);
    g_assert_cmpint(g_chmod(ip, 0755), ==, 0);
    g_free(body); g_free(quoted_log); g_free(ip);
    return bin;
}

static gchar *_pb_mock_ip_blocks_state_commit(const gchar *base,
                                               const gchar *log_path,
                                               const gchar *blocked_state)
{
    gchar *bin = g_build_filename(base, "bin", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bin, 0700), ==, 0);
    gchar *ip = g_build_filename(bin, "ip", NULL);
    gchar *quoted_log = g_shell_quote(log_path);
    gchar *quoted_state = g_shell_quote(blocked_state);
    gchar *body = g_strdup_printf(
        "#!/bin/sh\nprintf '%%s\\n' \"$*\" >> %s\n"
        "if [ \"$*\" = 'link set dev enptest0 up' ]; then "
        "printf 'blocked\\n' > %s; fi\nexit 0\n",
        quoted_log, quoted_state);
    _pb_write(ip, body);
    g_assert_cmpint(g_chmod(ip, 0755), ==, 0);
    g_free(body); g_free(quoted_state); g_free(quoted_log); g_free(ip);
    return bin;
}

static gchar *_pb_mock_ip_fail_mtu(const gchar *base, const gchar *log_path)
{
    gchar *bin = g_build_filename(base, "bin", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bin, 0700), ==, 0);
    gchar *ip = g_build_filename(bin, "ip", NULL);
    gchar *quoted_log = g_shell_quote(log_path);
    gchar *body = g_strdup_printf(
        "#!/bin/sh\nprintf '%%s\\n' \"$*\" >> %s\n"
        "case \"$*\" in\n"
        "  'link set dev pcvbr0 mtu 1500') exit 1 ;;\n"
        "  *) exit 0 ;;\n"
        "esac\n", quoted_log);
    _pb_write(ip, body);
    g_assert_cmpint(g_chmod(ip, 0755), ==, 0);
    g_free(body); g_free(quoted_log); g_free(ip);
    return bin;
}

static void test_bridge_create_rolls_back_synchronously(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-bridge-rollback-XXXXXX", NULL);
    gchar *log = g_build_filename(base, "ip.log", NULL);
    gchar *bin = _pb_mock_ip_fail_mtu(base, log);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    GError *error = NULL;
    g_assert_false(network_bridge_create("pcvbr0", NULL, 1500, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(log, &commands, NULL, NULL));
    const gchar *created = strstr(commands, "link add name pcvbr0 type bridge");
    const gchar *failed = strstr(commands, "link set dev pcvbr0 mtu 1500");
    const gchar *deleted = strstr(commands, "link delete pcvbr0 type bridge");
    g_assert_nonnull(created);
    g_assert_nonnull(failed);
    g_assert_nonnull(deleted);
    g_assert_true(created < failed && failed < deleted);

    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(commands); g_free(mock_path); g_free(saved_path); g_free(bin);
    _pb_remove_tree(base);
    g_free(log); g_free(base);
}

static void test_generic_delete_refuses_unmanaged_host_uplink(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-bridge-delete-guard-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *brif = g_build_filename(sysroot, "pcvbr0", "brif", NULL);
    g_assert_cmpint(g_mkdir_with_parents(brif, 0700), ==, 0);
    gchar *uplink_entry = g_build_filename(brif, "enptest0", NULL);
    _pb_write(uplink_entry, "");
    gchar *log = g_build_filename(base, "ip.log", NULL);
    gchar *bin = _pb_mock_ip(base, log);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    GError *error = NULL;
    gchar *detected = NULL;
    g_assert_true(pcv_network_bridge_has_host_uplink_at(
        "pcvbr0", sysroot, &detected, &error));
    g_assert_no_error(error);
    g_assert_cmpstr(detected, ==, "enptest0");
    g_free(detected);

    g_assert_false(pcv_network_bridge_delete_at("pcvbr0", sysroot, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "unmanaged host uplink"));
    g_clear_error(&error);
    g_assert_false(g_file_test(log, G_FILE_TEST_EXISTS));

    g_remove(uplink_entry);
    gchar *guest_entry = g_build_filename(brif, "vnet7", NULL);
    _pb_write(guest_entry, "");
    g_assert_true(pcv_network_bridge_has_host_uplink_at(
        "pcvbr0", sysroot, &detected, &error));
    g_assert_no_error(error);
    g_assert_null(detected);

    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(guest_entry); g_free(mock_path); g_free(saved_path); g_free(bin);
    g_free(log); g_free(uplink_entry); g_free(brif); g_free(sysroot);
    _pb_remove_tree(base);
    g_free(base);
}

static void test_generic_delete_requires_product_record(void)
{
    gchar *base = g_dir_make_tmp("pcv-bridge-owner-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *rundir = g_build_filename(base, "run", NULL);
    gchar *bridge = g_build_filename(sysroot, "pcvbr0", NULL);
    gchar *record = g_build_filename(rundir, "dnsmasq-pcvbr0.meta", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bridge, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(rundir, 0700), ==, 0);
    GError *error = NULL;

    g_assert_false(pcv_network_bridge_has_record_at("pcvbr0", rundir));
    g_assert_false(pcv_network_delete_ownership_check_at("pcvbr0", rundir, sysroot, &error));
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
    g_assert_nonnull(strstr(error->message, "no PureCVisor record"));
    g_assert_nonnull(strstr(error->message, "force does not bypass"));
    g_clear_error(&error);

    g_assert_cmpint(g_mkdir(record, 0700), ==, 0);
    g_assert_false(pcv_network_delete_ownership_check_at("pcvbr0", rundir, sysroot, &error));
    g_clear_error(&error);
    g_assert_cmpint(g_rmdir(record), ==, 0);

    _pb_write(record, "{\"mode\":\"nat\",\"cidr\":\"10.9.0.1/24\"}");
    g_assert_true(pcv_network_bridge_has_record_at("pcvbr0", rundir));
    g_assert_true(pcv_network_delete_ownership_check_at("pcvbr0", rundir, sysroot, &error));
    g_assert_no_error(error);

    g_assert_true(pcv_network_delete_ownership_check_at("pcvbr9", rundir, sysroot, &error));
    g_assert_no_error(error);
    g_assert_false(pcv_network_bridge_has_record_at("pcvbr9", rundir));

    g_free(record); g_free(bridge); g_free(rundir); g_free(sysroot);
    _pb_remove_tree(base);
    g_free(base);
}


static void test_ovs_delete_judge(void)
{
#define OVS_ROWS(rows) "{\"data\":[" rows "],\"headings\":[\"name\",\"external_ids\"]}"
#define OVS_ROW(ids) "[\"pcvbr0\",[\"map\",[" ids "]]]"
    const struct {
        const gchar *json;
        PcvOvsDeleteVerdict verdict;
        const gchar *condition;
    } cases[] = {
        { OVS_ROWS(""), PCV_OVS_DELETE_ABSENT, NULL },
        { OVS_ROWS(OVS_ROW("")), PCV_OVS_DELETE_REFUSED, NULL },
        { OVS_ROWS(OVS_ROW("[\"ovn-nb-cfg\",\"3\"],[\"ct-zone-x\",\"1\"]")), PCV_OVS_DELETE_REFUSED, NULL },
        { OVS_ROWS(OVS_ROW("[\"purecvisor-owner\",\"local-vpc\"]")), PCV_OVS_DELETE_REFUSED, NULL },
        { OVS_ROWS(OVS_ROW("[\"purecvisor-owner\",\"dpdk-vhost\"]")), PCV_OVS_DELETE_REFUSED, NULL },
        { OVS_ROWS(OVS_ROW("[\"purecvisor-owner\",\"dpdk-bridge\"]")), PCV_OVS_DELETE_OWNED,
          "external_ids:purecvisor-owner=dpdk-bridge" },
        { OVS_ROWS(OVS_ROW("[\"pcv_overlay_name\",\"pcvbr0\"],[\"pcv_overlay_owner\",\"4f1c-9a\"]")),
          PCV_OVS_DELETE_OVERLAY, NULL },
        { OVS_ROWS(OVS_ROW("[\"pcv_overlay_owner\",\"4f1c-9a\"],[\"purecvisor-owner\",\"dpdk-bridge\"]")),
          PCV_OVS_DELETE_OVERLAY, NULL },
        { OVS_ROWS(OVS_ROW("[\"pcv_overlay_owner\",\"\"]")), PCV_OVS_DELETE_REFUSED, NULL },
        { OVS_ROWS(OVS_ROW("[\"pcv_overlay_name\",\"pcvbr0\"]")), PCV_OVS_DELETE_REFUSED, NULL },
        { "", PCV_OVS_DELETE_UNREADABLE, NULL },
        { "{\"data\":[", PCV_OVS_DELETE_UNREADABLE, NULL },
        { "[]", PCV_OVS_DELETE_UNREADABLE, NULL },
        { "{\"data\":{},\"headings\":[\"name\",\"external_ids\"]}", PCV_OVS_DELETE_UNREADABLE, NULL },
        { "{\"data\":[],\"headings\":[\"name\",\"ports\"]}", PCV_OVS_DELETE_UNREADABLE, NULL },
        { OVS_ROWS(OVS_ROW("") "," OVS_ROW("")), PCV_OVS_DELETE_UNREADABLE, NULL },
        { OVS_ROWS("[\"other0\",[\"map\",[[\"purecvisor-owner\",\"dpdk-bridge\"]]]]"), PCV_OVS_DELETE_UNREADABLE, NULL },
        { OVS_ROWS(OVS_ROW("[\"purecvisor-owner\",7]")), PCV_OVS_DELETE_UNREADABLE, NULL },
    };
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        gchar *condition = NULL;
        g_test_message("ovs delete judge case %" G_GSIZE_FORMAT, i);
        g_assert_cmpint(pcv_network_ovs_delete_judge(cases[i].json, "pcvbr0", &condition), ==, cases[i].verdict);
        g_assert_cmpstr(condition, ==, cases[i].condition);
        g_free(condition);
    }
    gchar *condition = NULL;
    g_assert_cmpint(pcv_network_ovs_delete_judge(NULL, "pcvbr0", &condition), ==, PCV_OVS_DELETE_UNREADABLE);
    g_assert_null(condition);

    g_assert_cmpint(pcv_network_ovs_delete_judge(
        "{\"data\":[[\"br-int\",[\"map\",[[\"ovn-nb-cfg\",\"199\"],[\"ovn-nb-cfg-ts\",\"1796660414641\"],"
        "[\"ovn-startup-ts\",\"1796666273346\"]]]]],\"headings\":[\"name\",\"external_ids\"]}",
        "br-int", &condition), ==, PCV_OVS_DELETE_REFUSED);
    g_assert_null(condition);
#undef OVS_ROW
#undef OVS_ROWS
}

static void test_bridge_delete_failure_is_not_success_with_null_error(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-bridge-delete-fail-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    g_assert_cmpint(g_mkdir_with_parents(sysroot, 0700), ==, 0);
    gchar *bin = g_build_filename(base, "bin", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bin, 0700), ==, 0);
    gchar *ip = g_build_filename(bin, "ip", NULL);
    _pb_write(ip,
        "#!/bin/sh\n"
        "case \"$*\" in\n"
        "  'link delete pcvtdel0 type bridge') echo 'RTNETLINK answers: Operation not permitted' >&2; exit 2 ;;\n"
        "  *) exit 0 ;;\n"
        "esac\n");
    g_assert_cmpint(g_chmod(ip, 0755), ==, 0);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    gchar *run = g_build_filename(base, "run", NULL);
    g_assert_cmpint(g_mkdir_with_parents(run, 0700), ==, 0);
    gchar *conf = g_build_filename(run, "dnsmasq-pcvtdel0.conf", NULL);
    gchar *meta = g_build_filename(run, "dnsmasq-pcvtdel0.meta", NULL);
    _pb_write(conf, "port=0\n");
    _pb_write(meta, "{}");
    pcv_network_rundir_set_for_test(run);

    g_assert_false(pcv_network_bridge_delete_at("pcvtdel0", sysroot, NULL));
    GError *error = NULL;
    g_assert_false(pcv_network_bridge_delete_at("pcvtdel0", sysroot, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    g_assert_false(g_file_test(conf, G_FILE_TEST_EXISTS));
    g_assert_true(g_file_test(meta, G_FILE_TEST_EXISTS));

    pcv_network_rundir_set_for_test(NULL);
    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(run); g_free(conf); g_free(meta);
    g_free(mock_path); g_free(saved_path); g_free(ip); g_free(bin); g_free(sysroot);
    _pb_remove_tree(base);
    g_free(base);
}

static void test_qos_target_requires_product_record(void)
{
    gchar *base = g_dir_make_tmp("pcv-qos-target-XXXXXX", NULL);
    gchar *rundir = g_build_filename(base, "run", NULL);
    gchar *state = g_build_filename(base, "state", NULL);
    g_assert_cmpint(g_mkdir_with_parents(rundir, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(state, 0700), ==, 0);
    g_assert_false(pcv_network_qos_target_is_product_at("virbr0", rundir, state));
    g_assert_false(pcv_network_qos_target_is_product_at("", rundir, state));
    g_assert_false(pcv_network_qos_target_is_product_at(NULL, rundir, state));
    gchar *record = g_build_filename(rundir, "dnsmasq-pcvbr0.meta", NULL);
    _pb_write(record, "{\"mode\":\"nat\",\"cidr\":\"10.9.0.1/24\"}");
    g_assert_true(pcv_network_qos_target_is_product_at("pcvbr0", rundir, state));
    g_assert_false(pcv_network_qos_target_is_product_at("pcvbr1", rundir, state));
    gchar *phys = g_build_filename(state, "pcvphy0.json", NULL);
    _pb_write(phys, "{}");
    g_assert_true(pcv_network_qos_target_is_product_at("pcvphy0", rundir, state));
    g_free(phys); g_free(record); g_free(state); g_free(rundir);
    _pb_remove_tree(base);
    g_free(base);
}

static void test_live_l3_mutation_guard_blocks_physical_state_and_uplink(void)
{
    gchar *base = g_dir_make_tmp("pcv-live-l3-guard-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *state = g_build_filename(base, "state", NULL);
    gchar *bridge_kind = g_build_filename(sysroot, "pcvbr0", "bridge", NULL);
    gchar *brif = g_build_filename(sysroot, "pcvbr0", "brif", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bridge_kind, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(brif, 0700), ==, 0);

    gchar *reason = NULL;
    g_assert_true(pcv_network_live_l3_mutation_allowed_at(
        "pcvbr0", state, sysroot, &reason));
    g_assert_null(reason);

    gchar *uplink = g_build_filename(brif, "enptest0", NULL);
    _pb_write(uplink, "");
    g_assert_false(pcv_network_live_l3_mutation_allowed_at(
        "pcvbr0", state, sysroot, &reason));
    g_assert_nonnull(reason);
    g_assert_nonnull(strstr(reason, "host uplink"));
    g_clear_pointer(&reason, g_free);
    g_remove(uplink);

    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(
        state, "pcvbr0", "enptest0", 1500, TRUE, &error));
    g_assert_no_error(error);
    g_assert_false(pcv_network_live_l3_mutation_allowed_at(
        "pcvbr0", state, sysroot, &reason));
    g_assert_nonnull(reason);
    g_assert_nonnull(strstr(reason, "physical bridge"));
    g_free(reason);

    g_free(uplink); g_free(brif); g_free(bridge_kind);
    _pb_remove_tree(base);
    g_free(state); g_free(sysroot); g_free(base);
}

static void test_physical_transaction_commits_state(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-physical-txn-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    gchar *state = g_build_filename(base, "state", NULL);
    gchar *log = g_build_filename(base, "ip.log", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    gchar *bin = _pb_mock_ip(base, log);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    GError *error = NULL;
    g_assert_true(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, sysroot, procroot, state, &error));
    g_assert_no_error(error);
    gchar *record = g_build_filename(state, "pcvbr0.json", NULL);
    g_assert_true(g_file_test(record, G_FILE_TEST_IS_REGULAR));
    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(log, &commands, NULL, NULL));
    g_assert_nonnull(strstr(commands, "link add name pcvbr0 type bridge"));
    g_assert_nonnull(strstr(commands, "link set enptest0 master pcvbr0"));
    g_assert_nonnull(strstr(commands, "link set dev enptest0 up"));
    g_assert_null(strstr(commands, "nomaster"));

                                                           
    gsize first_commands_len = strlen(commands);
    g_assert_false(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, sysroot, procroot, state, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "already has desired state"));
    g_clear_error(&error);
    gchar *commands_after_retry = NULL;
    g_assert_true(g_file_get_contents(log, &commands_after_retry, NULL, NULL));
    g_assert_cmpuint(strlen(commands_after_retry), ==, first_commands_len);

    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(commands_after_retry); g_free(commands); g_free(record);
    g_free(mock_path); g_free(saved_path); g_free(bin);
    _pb_remove_tree(base);
    g_free(log); g_free(state); g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_transaction_rolls_back_state_failure(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-physical-txn-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    gchar *blocked_state = g_build_filename(base, "not-a-directory", NULL);
    gchar *log = g_build_filename(base, "ip.log", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    gchar *bin = _pb_mock_ip_blocks_state_commit(base, log, blocked_state);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    GError *error = NULL;
    g_assert_false(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, sysroot, procroot, blocked_state, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(log, &commands, NULL, NULL));
    const gchar *bound = strstr(commands, "link set enptest0 master pcvbr0");
    const gchar *detached = strstr(commands, "link set enptest0 nomaster");
    const gchar *deleted = strstr(commands, "link delete pcvbr0 type bridge");
    g_assert_nonnull(bound);
    g_assert_nonnull(detached);
    g_assert_nonnull(deleted);
    g_assert_true(bound < detached && detached < deleted);

    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(commands); g_free(mock_path); g_free(saved_path); g_free(bin);
    _pb_remove_tree(base);
    g_free(log); g_free(blocked_state); g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_delete_restores_admin_and_removes_state(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-physical-delete-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    gchar *state = g_build_filename(base, "state", NULL);
    gchar *log = g_build_filename(base, "ip.log", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    gchar *master = g_build_filename(sysroot, "enptest0", "master", NULL);
    g_assert_cmpint(symlink("../../pcvbr0", master), ==, 0);
    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(
        state, "pcvbr0", "enptest0", 1500, FALSE, &error));
    g_assert_no_error(error);
    gchar *record = g_build_filename(state, "pcvbr0.json", NULL);
    gchar *bin = _pb_mock_ip(base, log);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    g_assert_true(pcv_network_physical_bridge_delete_at(
        "pcvbr0", sysroot, state, &error));
    g_assert_no_error(error);
    g_assert_false(g_file_test(record, G_FILE_TEST_EXISTS));
    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(log, &commands, NULL, NULL));
    const gchar *detached = strstr(commands, "link set enptest0 nomaster");
    const gchar *restored = strstr(commands, "link set dev enptest0 down");
    const gchar *deleted = strstr(commands, "link delete pcvbr0 type bridge");
    g_assert_nonnull(detached);
    g_assert_nonnull(restored);
    g_assert_nonnull(deleted);
    g_assert_true(detached < restored && restored < deleted);

    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(commands); g_free(mock_path); g_free(saved_path); g_free(bin);
    g_free(record); g_free(master);
    _pb_remove_tree(base);
    g_free(log); g_free(state); g_free(procroot); g_free(sysroot); g_free(base);
}

static void test_physical_reconcile_idempotent_and_drift_closed(void)
{
    pcv_spawn_launcher_shutdown();
    gchar *base = g_dir_make_tmp("pcv-physical-reconcile-XXXXXX", NULL);
    gchar *sysroot = g_build_filename(base, "sys", NULL);
    gchar *procroot = g_build_filename(base, "proc", NULL);
    gchar *state = g_build_filename(base, "state", NULL);
    gchar *log = g_build_filename(base, "ip.log", NULL);
    _pb_fixture_create(sysroot, procroot, "enptest0");
    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(
        state, "pcvbr0", "enptest0", 1500, TRUE, &error));
    g_assert_no_error(error);

    gchar *bridge_kind = g_build_filename(sysroot, "pcvbr0", "bridge", NULL);
    g_assert_cmpint(g_mkdir_with_parents(bridge_kind, 0700), ==, 0);
    gchar *master = g_build_filename(sysroot, "enptest0", "master", NULL);
    g_assert_cmpint(symlink("../../pcvbr0", master), ==, 0);
    gchar *bin = _pb_mock_ip(base, log);
    gchar *saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", bin, saved_path ? saved_path : "");
    g_setenv("PATH", mock_path, TRUE);

    g_assert_true(pcv_network_reconcile_physical_bridges_at(
        state, sysroot, procroot, NULL, &error));
    g_assert_no_error(error);
    g_assert_false(g_file_test(log, G_FILE_TEST_EXISTS));                           

                                                                
                                                        
    gchar *route = g_build_filename(procroot, "net", "route", NULL);
    _pb_write(route,
        "Iface\tDestination\tGateway\tFlags\n"
        "enptest0\t00000000\t0100000A\t0003\n");
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        state, sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "default route"));
    g_clear_error(&error);
    g_assert_false(g_file_test(log, G_FILE_TEST_EXISTS));

                                                                
    g_remove(master);
    gchar *bridge_dir = g_build_filename(sysroot, "pcvbr0", NULL);
    _pb_remove_tree(bridge_dir);
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        state, sysroot, procroot, NULL, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    g_assert_false(g_file_test(log, G_FILE_TEST_EXISTS));

    if (saved_path) g_setenv("PATH", saved_path, TRUE); else g_unsetenv("PATH");
    g_free(route); g_free(bridge_dir); g_free(mock_path); g_free(saved_path); g_free(bin);
    g_free(master); g_free(bridge_kind);
    _pb_remove_tree(base);
    g_free(log); g_free(state); g_free(procroot); g_free(sysroot); g_free(base);
}

#define NM_TEST_GUIDE_TITLE "전용 업링크와 NetworkManager"
#define NM_WHY_MANAGED  "NetworkManager manages this device (state '"
#define NM_WHY_MISSING  "device is not in the NetworkManager device list"
#define NM_WHY_STARTING "NetworkManager is still starting"
#define NM_WHY_NOT_UP   "NetworkManager is enabled but not running yet"
#define NM_WHY_UNREAD   "NetworkManager state could not be read"
#define NM_BUDGET_ZERO  (-1)

static const gchar * const NM_READ_ARGV[] = {
    "systemctl is-enabled NetworkManager.service",
    "systemctl is-active NetworkManager.service",
    "nmcli -t -f RUNNING,STARTUP general",
    "nmcli -t -f DEVICE,STATE device",
    NULL
};
static const gchar NM_READ_LETTERS[] = "EAGD";

typedef struct {
    gchar *base;
    gchar *bin;
    gchar *casedir;
    gchar *calls;
    gchar *state;
    gchar *nm_root;
    gchar *sysroot;
    gchar *procroot;
    gchar *iplog;
    gchar *saved_path;
} NmFake;

static void _nmf_write_tool(const NmFake *f, const gchar *tool, const gchar *argv_a, const gchar *key_a,
                            const gchar *argv_b, const gchar *key_b)
{
    gchar *path = g_build_filename(f->bin, tool, NULL);
    gchar *qcalls = g_shell_quote(f->calls);
    gchar *qcase = g_shell_quote(f->casedir);
    gchar *body = g_strdup_printf(
        "#!/bin/sh\n"
        "printf '%%s\\n' \"%s $*\" >> %s\n"
        "case \"$*\" in\n"
        "  '%s') k=%s ;;\n"
        "  '%s') k=%s ;;\n"
        "  *) exit 97 ;;\n"
        "esac\n"
        "d=%s\n"
        "if [ -f \"$d/$k.sleep\" ]; then read -r s < \"$d/$k.sleep\"; exec sleep \"$s\"; fi\n"
        "if [ -f \"$d/$k.out\" ]; then cat \"$d/$k.out\"; fi\n"
        "rc=0\n"
        "if [ -f \"$d/$k.rc\" ]; then read -r rc < \"$d/$k.rc\"; fi\n"
        "exit \"$rc\"\n",
        tool, qcalls, argv_a, key_a, argv_b, key_b, qcase);
    _pb_write(path, body);
    g_assert_cmpint(g_chmod(path, 0755), ==, 0);
    g_free(body); g_free(qcase); g_free(qcalls); g_free(path);
}

static NmFake *_nmf_new(void)
{
    pcv_spawn_launcher_shutdown();
    NmFake *f = g_new0(NmFake, 1);
    f->base = g_dir_make_tmp("pcv-nm-view-XXXXXX", NULL);
    g_assert_nonnull(f->base);
    f->bin = g_build_filename(f->base, "nmbin", NULL);
    f->casedir = g_build_filename(f->base, "case", NULL);
    f->calls = g_build_filename(f->base, "calls.log", NULL);
    f->state = g_build_filename(f->base, "state", NULL);
    f->nm_root = g_strconcat(f->state, ".nm-root", NULL);
    f->sysroot = g_build_filename(f->base, "sys", NULL);
    f->procroot = g_build_filename(f->base, "proc", NULL);
    f->iplog = g_build_filename(f->base, "ip.log", NULL);
    g_assert_cmpint(g_mkdir_with_parents(f->bin, 0700), ==, 0);
    g_assert_cmpint(g_mkdir_with_parents(f->casedir, 0700), ==, 0);
    _nmf_write_tool(f, "systemctl", "is-enabled NetworkManager.service", "is-enabled",
                    "is-active NetworkManager.service", "is-active");
    _nmf_write_tool(f, "nmcli", "-t -f RUNNING,STARTUP general", "general",
                    "-t -f DEVICE,STATE device", "device");
    f->saved_path = g_strdup(g_getenv("PATH"));
    gchar *mock_path = g_strdup_printf("%s:%s", f->bin, f->saved_path ? f->saved_path : "");
    g_setenv("PATH", mock_path, TRUE);
    g_free(mock_path);
    return f;
}

static void _nmf_free(NmFake *f)
{
    if (f->saved_path) g_setenv("PATH", f->saved_path, TRUE); else g_unsetenv("PATH");
    _pb_remove_tree(f->base);
    g_free(f->saved_path); g_free(f->iplog); g_free(f->procroot); g_free(f->sysroot);
    g_free(f->nm_root); g_free(f->state); g_free(f->calls);
    g_free(f->casedir); g_free(f->bin); g_free(f->base); g_free(f);
}

static void _nmf_with_net(const NmFake *f, const gchar *iface)
{
    _pb_fixture_create(f->sysroot, f->procroot, iface);
    gchar *ipbin = _pb_mock_ip(f->base, f->iplog);
    gchar *mock_path = g_strdup_printf("%s:%s:%s", f->bin, ipbin, f->saved_path ? f->saved_path : "");
    g_setenv("PATH", mock_path, TRUE);
    g_free(mock_path); g_free(ipbin);
}

static void _nmf_case_file(const NmFake *f, const gchar *key, const gchar *suffix, const gchar *value)
{
    gchar *name = g_strconcat(key, suffix, NULL);
    gchar *path = g_build_filename(f->casedir, name, NULL);
    if (value) _pb_write(path, value); else g_remove(path);
    g_free(path); g_free(name);
}

static void _nmf_case(const NmFake *f, const gchar *key, const gchar *out, gint rc)
{
    gchar *out_nl = out ? g_strconcat(out, "\n", NULL) : NULL;
    gchar *rc_text = g_strdup_printf("%d\n", rc);
    _nmf_case_file(f, key, ".out", out_nl);
    _nmf_case_file(f, key, ".rc", rc_text);
    _nmf_case_file(f, key, ".sleep", NULL);
    g_free(rc_text); g_free(out_nl);
}

static void _nmf_root(const NmFake *f, const gchar *kind)
{
    g_remove(f->nm_root);
    if (g_strcmp0(kind, "dir") == 0)
        g_assert_cmpint(g_mkdir_with_parents(f->nm_root, 0700), ==, 0);
    else if (g_strcmp0(kind, "file") == 0)
        _pb_write(f->nm_root, "not a directory\n");
    else if (g_strcmp0(kind, "dangling") == 0)
        g_assert_cmpint(symlink("no-such-target", f->nm_root), ==, 0);
    else
        g_assert_cmpstr(kind, ==, "none");
}

static void _nmf_running(const NmFake *f, const gchar *general, const gchar *device)
{
    _nmf_root(f, "dir");
    _nmf_case(f, "is-enabled", "enabled", 0);
    _nmf_case(f, "is-active", "active", 0);
    _nmf_case(f, "general", general, 0);
    _nmf_case(f, "device", device, 0);
}

static gchar *_nmf_calls(const NmFake *f)
{
    gchar *text = NULL;
    return g_file_get_contents(f->calls, &text, NULL, NULL) ? text : NULL;
}

static void _nmf_assert_calls(const NmFake *f, const gchar *letters)
{
    gchar *actual = _nmf_calls(f);
    if (!*letters) {
        g_assert_null(actual);
        return;
    }
    GString *want = g_string_new(NULL);
    for (const gchar *p = letters; *p; p++) {
        const gchar *at = strchr(NM_READ_LETTERS, *p);
        g_assert_nonnull(at);
        g_string_append_printf(want, "%s\n", NM_READ_ARGV[at - NM_READ_LETTERS]);
    }
    g_assert_cmpstr(actual, ==, want->str);
    g_string_free(want, TRUE);
    g_free(actual);
}

typedef struct {
    const gchar *name;
    const gchar *root;
    const gchar *enabled; gint enabled_rc;
    const gchar *active;  gint active_rc;
    const gchar *general; gint general_rc;
    const gchar *device;
    const gchar *sleep_key;
    gint budget;
    const gchar *iface;
    const gchar *reason;
    const gchar *calls;
} NmRow;

static void _nm_row_run(const NmFake *f, const NmRow *r)
{
    const gchar *iface = r->iface ? r->iface : "enptest0";
    guint budget = r->budget == NM_BUDGET_ZERO ? 0 : (r->budget ? (guint)r->budget : 15);
    g_test_message("nm_view row: %s", r->name);
    g_remove(f->calls);
    _nmf_root(f, r->root ? r->root : "dir");
    _nmf_case(f, "is-enabled", r->enabled, r->enabled_rc);
    _nmf_case(f, "is-active", r->active, r->active_rc);
    _nmf_case(f, "general", r->general, r->general_rc);
    _nmf_case(f, "device", r->device, 0);
    if (r->sleep_key) _nmf_case_file(f, r->sleep_key, ".sleep", "30\n");

    PcvNmView *view = pcv_nm_uplink_view_take_at(f->nm_root, budget);
    g_assert_nonnull(view);
    GError *error = NULL;
    gboolean allowed = pcv_nm_uplink_view_allows(view, iface, &error);
    pcv_nm_uplink_view_free(view);
    if (!r->reason) {
        g_assert_no_error(error);
        g_assert_true(allowed);
    } else {
        g_assert_false(allowed);
        g_assert_nonnull(error);
        gchar *head = g_strdup_printf("dedicated uplink '%s' refused: ", iface);
        g_assert_true(g_str_has_prefix(error->message, head));
        g_assert_true(g_str_has_suffix(error->message,
                                       "; see guide section \"" NM_TEST_GUIDE_TITLE "\""));
        if (*r->reason && !strstr(error->message, r->reason))
            g_error("nm_view row %s: reason '%s' not in '%s'", r->name, r->reason, error->message);
        static const gchar * const phrases[] = {NM_WHY_MANAGED, NM_WHY_MISSING, NM_WHY_STARTING,
                                                NM_WHY_NOT_UP, NM_WHY_UNREAD};
        guint said = 0;
        for (gsize k = 0; k < G_N_ELEMENTS(phrases); k++)
            if (strstr(error->message, phrases[k])) said++;
        if (said != 1)
            g_error("nm_view row %s: %u reason phrases in '%s'", r->name, said, error->message);
        g_free(head);
        g_clear_error(&error);
    }
    _nmf_assert_calls(f, r->calls);
}

static void _nm_rows_run(const NmFake *f, const NmRow *rows, gsize n)
{
    for (gsize i = 0; i < n; i++) _nm_row_run(f, &rows[i]);
}

static const gchar * const NM_OFF_ENABLED[] = {"disabled", "masked", "masked-runtime", "not-found"};
static const gchar * const NM_OFF_ACTIVE[] = {"inactive", "failed"};

static void test_nm_view_table_rows(void)
{
    g_assert_cmpstr(PCV_NM_UPLINK_GUIDE_TITLE, ==, NM_TEST_GUIDE_TITLE);
    g_assert_cmpint(PCV_NM_UPLINK_VIEW_BUDGET_SEC, ==, 15);
    NmFake *f = _nmf_new();
    const NmRow rows[] = {

        { .name = "row1 not installed", .root = "none", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:connected", .reason = NULL, .calls = "" },

        { .name = "row1 counter: regular file", .root = "file", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:connected",
          .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },
        { .name = "row1 counter: dangling symlink", .root = "dangling", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:connected",
          .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },

        { .name = "row3 unmanaged", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "eno1:connected\nenptest0:unmanaged\nlo:unmanaged", .reason = NULL, .calls = "EAGD" },

        { .name = "row4 unavailable", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:unavailable", .reason = NM_WHY_MANAGED "unavailable')", .calls = "EAGD" },
        { .name = "row4 disconnected", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:disconnected", .reason = NM_WHY_MANAGED "disconnected')", .calls = "EAGD" },
        { .name = "row4 connecting", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:connecting (getting IP configuration)",
          .reason = NM_WHY_MANAGED "connecting (getting IP configuration)')", .calls = "EAGD" },
        { .name = "row4 connected externally", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:connected (externally)",
          .reason = NM_WHY_MANAGED "connected (externally)')", .calls = "EAGD" },
        { .name = "row4 connected", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:connected", .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));

    for (gsize e = 0; e < G_N_ELEMENTS(NM_OFF_ENABLED); e++) {
        for (gsize a = 0; a < G_N_ELEMENTS(NM_OFF_ACTIVE); a++) {
            gchar *name = g_strdup_printf("row2 %s + %s", NM_OFF_ENABLED[e], NM_OFF_ACTIVE[a]);
            NmRow row = { .name = name, .enabled = NM_OFF_ENABLED[e], .enabled_rc = e == 3 ? 4 : 1,
                          .active = NM_OFF_ACTIVE[a], .active_rc = 3, .general = "running:started",
                          .device = "enptest0:connected", .reason = NULL, .calls = "EA" };
            _nm_row_run(f, &row);
            g_free(name);
        }
    }
    _nmf_free(f);
}

static void test_nm_view_row2_requires_both(void)
{
    NmFake *f = _nmf_new();
    for (gsize e = 0; e < G_N_ELEMENTS(NM_OFF_ENABLED); e++) {
        gchar *name = g_strdup_printf("%s but active", NM_OFF_ENABLED[e]);
        NmRow unmanaged = { .name = name, .enabled = NM_OFF_ENABLED[e], .enabled_rc = e == 3 ? 4 : 1,
                            .active = "active", .general = "running:started",
                            .device = "enptest0:unmanaged", .reason = NULL, .calls = "EAGD" };
        NmRow managed = unmanaged;
        managed.device = "enptest0:connected";
        managed.reason = NM_WHY_MANAGED "connected')";
        _nm_row_run(f, &unmanaged);
        _nm_row_run(f, &managed);
        g_free(name);
    }
    _nmf_free(f);
}

static void test_nm_view_unit_tokens_refused(void)
{
    static const gchar * const not_off[] = {"enabled", "static", "indirect", "linked", "alias",
                                            "enabled-runtime"};
    static const gchar * const transient[] = {"activating", "deactivating", "reloading"};
    NmFake *f = _nmf_new();
    for (gsize i = 0; i < G_N_ELEMENTS(not_off); i++) {
        NmRow row = { .name = not_off[i], .enabled = not_off[i], .active = "inactive", .active_rc = 3,
                      .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged",
                      .reason = "", .calls = "EAG" };
        _nm_row_run(f, &row);
    }
    for (gsize i = 0; i < G_N_ELEMENTS(transient); i++) {
        NmRow row = { .name = transient[i], .enabled = "disabled", .enabled_rc = 1,
                      .active = transient[i], .active_rc = 3, .general = NULL, .general_rc = 8,
                      .device = "enptest0:unmanaged", .reason = "", .calls = "EAG" };
        _nm_row_run(f, &row);
    }
    const NmRow empty = { .name = "both unit outputs empty", .enabled = NULL, .enabled_rc = 1,
                          .active = NULL, .active_rc = 3, .general = NULL, .general_rc = 8,
                          .device = "enptest0:unmanaged", .reason = "", .calls = "EAG" };
    _nm_row_run(f, &empty);
    _nmf_free(f);
}

static void test_nm_view_general_not_started(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "starting", .enabled = "enabled", .active = "active", .general = "running:starting",
          .device = "enptest0:unmanaged", .reason = NM_WHY_STARTING, .calls = "EAG" },
        { .name = "empty general", .enabled = "enabled", .active = "active", .general = NULL,
          .device = "enptest0:unmanaged", .reason = "", .calls = "EAG" },
        { .name = "extra line", .enabled = "enabled", .active = "active",
          .general = "running:started\nrunning:started", .device = "enptest0:unmanaged",
          .reason = "", .calls = "EAG" },
        { .name = "longer string", .enabled = "enabled", .active = "active",
          .general = "running:started:extra", .device = "enptest0:unmanaged",
          .reason = "", .calls = "EAG" },
        { .name = "not running", .enabled = "enabled", .active = "active", .general = "not running:unknown",
          .device = "enptest0:unmanaged", .reason = "", .calls = "EAG" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_exit_code_not_decisive(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "exit 0 + garbage", .enabled = "enabled", .active = "active", .general = "garbage",
          .general_rc = 0, .device = "enptest0:unmanaged", .reason = NM_WHY_UNREAD, .calls = "EAG" },
        { .name = "exit 8 + started + unmanaged", .enabled = "enabled", .active = "active",
          .general = "running:started", .general_rc = 8, .device = "enptest0:unmanaged",
          .reason = NULL, .calls = "EAGD" },
        { .name = "exit 8 + started + connected", .enabled = "enabled", .active = "active",
          .general = "running:started", .general_rc = 8, .device = "enptest0:connected",
          .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },
        { .name = "exit 8 + non-token", .enabled = "enabled", .active = "active",
          .general = "Error: NetworkManager is not running.", .general_rc = 8,
          .device = "enptest0:unmanaged", .reason = NM_WHY_UNREAD, .calls = "EAG" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_device_missing(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "absent", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "eno1:connected\nlo:unmanaged", .reason = NM_WHY_MISSING, .calls = "EAGD" },
        { .name = "longer neighbour", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest00:unmanaged\nxenptest0:unmanaged", .reason = NM_WHY_MISSING, .calls = "EAGD" },
        { .name = "shorter neighbour", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest:unmanaged\nenptest0:connected", .iface = "enptest",
          .reason = NULL, .calls = "EAGD" },
        { .name = "empty device list", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = NULL, .reason = NM_WHY_UNREAD, .calls = "EAGD" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_device_state_exact(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "longer state", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:unmanagedX", .reason = NM_WHY_MANAGED "unmanagedX')", .calls = "EAGD" },
        { .name = "state with an extra field", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:unmanaged:x",
          .reason = NM_WHY_MANAGED "unmanaged:x')", .calls = "EAGD" },
        { .name = "capitalised state", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:Unmanaged", .reason = NM_WHY_MANAGED "Unmanaged')", .calls = "EAGD" },
        { .name = "duplicate: unmanaged then connected", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:unmanaged\nenptest0:connected",
          .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },
        { .name = "duplicate: connected then unmanaged", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:connected\nenptest0:unmanaged",
          .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },
        { .name = "duplicate: both unmanaged", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:unmanaged\nenptest0:unmanaged",
          .reason = NULL, .calls = "EAGD" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_device_state_whitespace(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "space after colon", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "eno1:connected\nenptest0: unmanaged", .reason = NULL, .calls = "EAGD" },
        { .name = "trailing tab", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:unmanaged\t\nlo:unmanaged", .reason = NULL, .calls = "EAGD" },
        { .name = "CRLF line ends", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "eno1:connected\r\nenptest0:unmanaged\r\nlo:unmanaged\r", .reason = NULL, .calls = "EAGD" },
        { .name = "managed state with whitespace", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0: connected \t",
          .reason = NM_WHY_MANAGED "connected')", .calls = "EAGD" },
        { .name = "leading space before the name", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "eno1:connected\n enptest0:unmanaged",
          .reason = NM_WHY_MISSING, .calls = "EAGD" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_lstat_other_errno(void)
{
    if (geteuid() == 0) {
        g_test_skip("root는 탐색 권한이 없는 디렉터리도 지나가 EACCES를 만들 수 없다");
        return;
    }
    NmFake *f = _nmf_new();
    gchar *locked = g_build_filename(f->base, "locked", NULL);
    gchar *root = g_build_filename(locked, "nm-root", NULL);
    g_assert_cmpint(g_mkdir_with_parents(locked, 0700), ==, 0);
    _nmf_case(f, "is-enabled", "enabled", 0);
    _nmf_case(f, "is-active", "active", 0);
    _nmf_case(f, "general", "running:started", 0);
    _nmf_case(f, "device", "enptest0:disconnected", 0);
    g_assert_cmpint(g_chmod(locked, 0000), ==, 0);
    PcvNmView *view = pcv_nm_uplink_view_take_at(root, 15);
    g_assert_cmpint(g_chmod(locked, 0700), ==, 0);
    GError *error = NULL;
    g_assert_false(pcv_nm_uplink_view_allows(view, "enptest0", &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, NM_WHY_MANAGED "disconnected')"));
    g_clear_error(&error);
    pcv_nm_uplink_view_free(view);
    _nmf_assert_calls(f, "EAGD");
    g_free(root); g_free(locked);
    _nmf_free(f);
}

static void test_nm_view_budget_stops(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "is-enabled sleeps", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:unmanaged", .sleep_key = "is-enabled",
          .budget = 1, .reason = NM_WHY_UNREAD, .calls = "E" },
        { .name = "general sleeps", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:unmanaged", .sleep_key = "general",
          .budget = 2, .reason = NM_WHY_UNREAD, .calls = "EAG" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_budget_is_per_view(void)
{
    NmFake *f = _nmf_new();
    _nmf_root(f, "dir");
    _nmf_case(f, "is-enabled", "enabled", 0);
    _nmf_case(f, "is-active", "active", 0);
    _nmf_case(f, "general", "running:started", 0);
    _nmf_case(f, "device", "enptest0:unmanaged", 0);
    _nmf_case_file(f, "is-enabled", ".sleep", "1.2\n");
    _nmf_case_file(f, "is-active", ".sleep", "1.2\n");
    PcvNmView *view = pcv_nm_uplink_view_take_at(f->nm_root, 2);
    GError *error = NULL;
    g_assert_false(pcv_nm_uplink_view_allows(view, "enptest0", &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, NM_WHY_UNREAD));
    g_clear_error(&error);
    pcv_nm_uplink_view_free(view);
    gchar *calls = _nmf_calls(f);
    g_assert_nonnull(calls);
    g_assert_true(g_str_has_prefix(calls, "systemctl is-enabled NetworkManager.service\n"));
    g_assert_null(strstr(calls, "nmcli"));
    g_free(calls);
    _nmf_free(f);
}

static void test_nm_view_budget_zero_no_spawn(void)
{
    NmFake *f = _nmf_new();
    const NmRow row = { .name = "budget zero", .enabled = "enabled", .active = "active",
                        .general = "running:started", .device = "enptest0:unmanaged",
                        .budget = NM_BUDGET_ZERO, .reason = NM_WHY_UNREAD, .calls = "" };
    _nm_row_run(f, &row);
    GError *error = NULL;
    g_assert_false(pcv_nm_uplink_view_allows(NULL, "enptest0", &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, NM_WHY_UNREAD));
    g_clear_error(&error);
    _nmf_free(f);
}

static void test_nm_view_reason_mapping(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "1 managed", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:disconnected", .reason = NM_WHY_MANAGED "disconnected')", .calls = "EAGD" },
        { .name = "2 not in list", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "eno1:unmanaged", .reason = NM_WHY_MISSING, .calls = "EAGD" },
        { .name = "3 starting", .enabled = "enabled", .active = "active", .general = "running:starting",
          .device = "enptest0:unmanaged", .reason = NM_WHY_STARTING, .calls = "EAG" },

        { .name = "3 before 4", .enabled = "enabled", .active = "activating", .active_rc = 3,
          .general = "running:starting", .device = "enptest0:unmanaged",
          .reason = NM_WHY_STARTING, .calls = "EAG" },
        { .name = "4 enabled, not running yet", .enabled = "enabled", .active = "inactive", .active_rc = 3,
          .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged",
          .reason = NM_WHY_NOT_UP, .calls = "EAG" },

        { .name = "5 active but unreadable", .enabled = "enabled", .active = "active", .general = NULL,
          .general_rc = 8, .device = "enptest0:unmanaged", .reason = NM_WHY_UNREAD, .calls = "EAG" },

        { .name = "5 timeout beats 4", .enabled = "enabled", .active = "inactive", .active_rc = 3,
          .general = "running:started", .device = "enptest0:unmanaged", .sleep_key = "general",
          .budget = 2, .reason = NM_WHY_UNREAD, .calls = "EAG" },

        { .name = "4 enabled-runtime, inactive", .enabled = "enabled-runtime", .active = "inactive",
          .active_rc = 3, .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged",
          .reason = NM_WHY_NOT_UP " (is-enabled 'enabled-runtime', is-active 'inactive', general '')",
          .calls = "EAG" },
        { .name = "4 enabled, failed", .enabled = "enabled", .active = "failed", .active_rc = 3,
          .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged", .reason = NM_WHY_NOT_UP,
          .calls = "EAG" },
        { .name = "4 enabled, activating", .enabled = "enabled", .active = "activating", .active_rc = 3,
          .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged", .reason = NM_WHY_NOT_UP,
          .calls = "EAG" },
        { .name = "5 nothing could be run", .enabled = NULL, .enabled_rc = 127, .active = NULL,
          .active_rc = 127, .general = NULL, .general_rc = 127, .device = NULL,
          .reason = NM_WHY_UNREAD " (is-enabled '', is-active '', general '')", .calls = "EAG" },
        { .name = "5 unit absent without a not-found token", .enabled = NULL, .enabled_rc = 1,
          .active = "inactive", .active_rc = 3, .general = NULL, .general_rc = 127, .device = NULL,
          .reason = NM_WHY_UNREAD " (is-enabled '', is-active 'inactive', general '')", .calls = "EAG" },
        { .name = "5 disabled but activating", .enabled = "disabled", .enabled_rc = 1, .active = "activating",
          .active_rc = 3, .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged",
          .reason = NM_WHY_UNREAD " (is-enabled 'disabled', is-active 'activating', general '')",
          .calls = "EAG" },
        { .name = "5 static unit, inactive", .enabled = "static", .active = "inactive", .active_rc = 3,
          .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged", .reason = NM_WHY_UNREAD,
          .calls = "EAG" },
        { .name = "5 enabled, is-active unread", .enabled = "enabled", .active = NULL, .active_rc = 3,
          .general = NULL, .general_rc = 8, .device = "enptest0:unmanaged",
          .reason = NM_WHY_UNREAD " (is-enabled 'enabled', is-active '', general '')", .calls = "EAG" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void test_nm_view_only_read_argv(void)
{
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "allowed unmanaged", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = "enptest0:unmanaged", .reason = NULL, .calls = "EAGD" },
        { .name = "managed", .enabled = "enabled", .active = "active", .general = "running:started",
          .device = "enptest0:connected", .reason = NM_WHY_MANAGED, .calls = "EAGD" },
        { .name = "starting", .enabled = "enabled", .active = "active", .general = "running:starting",
          .device = "enptest0:unmanaged", .reason = NM_WHY_STARTING, .calls = "EAG" },
        { .name = "unit off", .enabled = "masked", .enabled_rc = 1, .active = "inactive", .active_rc = 3,
          .general = "running:started", .device = "enptest0:connected", .reason = NULL, .calls = "EA" },
    };
    gsize checked = 0;
    for (gsize i = 0; i < G_N_ELEMENTS(rows); i++) {
        _nm_row_run(f, &rows[i]);
        gchar *calls = _nmf_calls(f);
        g_assert_nonnull(calls);
        gchar **lines = g_strsplit(calls, "\n", -1);
        for (guint l = 0; lines[l]; l++) {
            if (!*lines[l]) continue;
            g_assert_true(g_strv_contains(NM_READ_ARGV, lines[l]));
            checked++;
        }
        g_strfreev(lines);
        g_free(calls);
    }
    g_assert_cmpuint(checked, ==, 4 + 4 + 3 + 2);
    _nmf_free(f);
}

static void test_nm_view_real_samples(void)
{
    static const gchar host_a_devices[] =
        "enptest1:connected\n"
        "enptest3:connected\n"
        "brtest0:connected (externally)\n"
        "brtest1:connected (externally)\n"
        "lo:connected (externally)\n"
        "brtest2:connected (externally)\n"
        "enptest0:disconnected\n"
        "enptest2:unavailable\n"
        "brtest3:unmanaged\n"
        "brtest4:unmanaged\n"
        "brtest5:unmanaged";
    static const gchar host_b_devices[] =
        "brtest0:unmanaged\n"
        "brtest1:unmanaged\n"
        "brtest2:unmanaged\n"
        "enptest1:unmanaged\n"
        "enptest2:unmanaged\n"
        "enptest0:unmanaged\n"
        "enptest3:unmanaged\n"
        "brtest3:unmanaged\n"
        "lo:unmanaged\n"
        "brtest4:unmanaged\n"
        "brtest5:unmanaged";
    NmFake *f = _nmf_new();
    const NmRow rows[] = {
        { .name = "host A: dedicated NIC disconnected", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = host_a_devices, .iface = "enptest0",
          .reason = NM_WHY_MANAGED "disconnected')", .calls = "EAGD" },
        { .name = "host A: unavailable NIC", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = host_a_devices, .iface = "enptest2",
          .reason = NM_WHY_MANAGED "unavailable')", .calls = "EAGD" },
        { .name = "host A: externally connected bridge", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = host_a_devices, .iface = "brtest0",
          .reason = NM_WHY_MANAGED "connected (externally)')", .calls = "EAGD" },
        { .name = "host A: unmanaged device", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = host_a_devices, .iface = "brtest3",
          .reason = NULL, .calls = "EAGD" },
        { .name = "host A: device not listed", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = host_a_devices, .iface = "enptest9",
          .reason = NM_WHY_MISSING, .calls = "EAGD" },
        { .name = "host B: every device unmanaged", .enabled = "enabled", .active = "active",
          .general = "running:started", .device = host_b_devices, .iface = "enptest0",
          .reason = NULL, .calls = "EAGD" },

        { .name = "unknown unit tokens (systemd 259)", .enabled = "not-found", .enabled_rc = 4,
          .active = "inactive", .active_rc = 4, .general = "running:started",
          .device = "enptest0:connected", .reason = NULL, .calls = "EA" },

        { .name = "table-only: unit absent, no not-found token", .enabled = NULL, .enabled_rc = 1,
          .active = "inactive", .active_rc = 3, .general = NULL, .general_rc = 127,
          .device = NULL, .reason = NM_WHY_UNREAD, .calls = "EAG" },

        { .name = "table-only: unit masked", .enabled = "masked", .enabled_rc = 1,
          .active = "inactive", .active_rc = 3, .general = NULL, .general_rc = 127,
          .device = NULL, .reason = NULL, .calls = "EA" },
    };
    _nm_rows_run(f, rows, G_N_ELEMENTS(rows));
    _nmf_free(f);
}

static void _nm_create_assert_untouched(const NmFake *f)
{
    gchar *record = g_build_filename(f->state, "pcvbr0.json", NULL);
    gchar *dropin_dir = g_strconcat(f->state, ".nm-conf.d", NULL);
    g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    g_assert_false(g_file_test(record, G_FILE_TEST_EXISTS));
    g_assert_false(g_file_test(dropin_dir, G_FILE_TEST_EXISTS));
    g_free(dropin_dir); g_free(record);
}

static void test_nm_create_refuses_managed(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "eno1:connected\nenptest0:disconnected");
    GError *error = NULL;
    g_assert_false(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, f->sysroot, f->procroot, f->state, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "'enptest0'"));
    g_assert_nonnull(strstr(error->message, NM_WHY_MANAGED "disconnected')"));
    g_assert_nonnull(strstr(error->message, NM_TEST_GUIDE_TITLE));
    g_clear_error(&error);
    _nm_create_assert_untouched(f);
    _nmf_assert_calls(f, "EAGD");
    _nmf_free(f);
}

static void test_nm_create_allows_unmanaged(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "eno1:connected\nenptest0:unmanaged");
    GError *error = NULL;
    g_assert_true(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, f->sysroot, f->procroot, f->state, &error));
    g_assert_no_error(error);
    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(f->iplog, &commands, NULL, NULL));
    g_assert_nonnull(strstr(commands, "link add name pcvbr0 type bridge"));
    g_assert_nonnull(strstr(commands, "link set enptest0 master pcvbr0"));
    g_free(commands);
    gchar *dropin_dir = g_strconcat(f->state, ".nm-conf.d", NULL);
    g_assert_false(g_file_test(dropin_dir, G_FILE_TEST_EXISTS));
    g_free(dropin_dir);
    _nmf_assert_calls(f, "EAGD");
    _nmf_free(f);
}

static void test_nm_create_refuses_unknown(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:starting", "enptest0:unmanaged");
    GError *error = NULL;
    g_assert_false(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, f->sysroot, f->procroot, f->state, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, NM_WHY_STARTING));
    g_assert_nonnull(strstr(error->message, NM_TEST_GUIDE_TITLE));
    g_clear_error(&error);
    _nm_create_assert_untouched(f);
    _nmf_free(f);
}

static void test_nm_create_preflight_first(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "enptest0:connected");
    gchar *route = g_build_filename(f->procroot, "net", "route", NULL);
    _pb_write(route,
        "Iface\tDestination\tGateway\tFlags\n"
        "enptest0\t00000000\t0100000A\t0003\n");
    GError *error = NULL;
    g_assert_false(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, f->sysroot, f->procroot, f->state, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "default route"));
    g_assert_null(strstr(error->message, "NetworkManager"));
    g_clear_error(&error);
    _nm_create_assert_untouched(f);
    _nmf_assert_calls(f, "");
    g_free(route);
    _nmf_free(f);
}

static void test_nm_create_not_installed(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "enptest0:connected");
    _nmf_root(f, "none");
    GError *error = NULL;
    g_assert_true(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, f->sysroot, f->procroot, f->state, &error));
    g_assert_no_error(error);
    g_assert_true(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    _nmf_assert_calls(f, "");
    _nmf_free(f);
}

static void _nm_recon_state(const NmFake *f, const gchar *bridge, const gchar *iface)
{
    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(f->state, bridge, iface, 1500, TRUE, &error));
    g_assert_no_error(error);
}

static void _nm_recon_kernel(const NmFake *f, const gchar *bridge, const gchar *iface, gboolean with_port)
{
    gchar *kind = g_build_filename(f->sysroot, bridge, "bridge", NULL);
    g_assert_cmpint(g_mkdir_with_parents(kind, 0700), ==, 0);
    if (with_port) {
        gchar *master = g_build_filename(f->sysroot, iface, "master", NULL);
        gchar *target = g_strconcat("../../", bridge, NULL);
        g_assert_cmpint(symlink(target, master), ==, 0);
        g_free(target); g_free(master);
    }
    g_free(kind);
}

static void _nm_recon_default_route(const NmFake *f, const gchar *iface)
{
    gchar *route = g_build_filename(f->procroot, "net", "route", NULL);
    gchar *body = g_strdup_printf("Iface\tDestination\tGateway\tFlags\n%s\t00000000\t0100000A\t0003\n", iface);
    _pb_write(route, body);
    g_free(body); g_free(route);
}

static void test_nm_reconcile_nonconverged_refused_no_bridge(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nmf_running(f, "running:started", "eno1:connected\nenptest0:disconnected");
    gchar *record = g_build_filename(f->state, "pcvbr0.json", NULL);
    gchar *before = NULL, *after = NULL;
    GStatBuf st_before, st_after;
    g_assert_true(g_file_get_contents(record, &before, NULL, NULL));
    g_assert_cmpint(g_stat(record, &st_before), ==, 0);

    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "pcvbr0: "));
    g_assert_nonnull(strstr(error->message, "'enptest0'"));
    g_assert_nonnull(strstr(error->message, NM_WHY_MANAGED "disconnected')"));
    g_assert_nonnull(strstr(error->message, NM_TEST_GUIDE_TITLE));
    g_clear_error(&error);
    g_assert_null(warnings);
    g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    g_assert_true(g_file_get_contents(record, &after, NULL, NULL));
    g_assert_cmpint(g_stat(record, &st_after), ==, 0);
    g_assert_cmpstr(before, ==, after);
    g_assert_true(st_before.st_ino == st_after.st_ino);
    g_free(after); g_free(before); g_free(record);
    _nmf_free(f);
}

static void test_nm_reconcile_nonconverged_refused_bridge_kept(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nm_recon_kernel(f, "pcvbr0", "enptest0", FALSE);
    _nmf_running(f, "running:started", "enptest0:connected");
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, NM_WHY_MANAGED "connected')"));
    g_clear_error(&error);
    g_assert_null(warnings);
    g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    _nmf_free(f);
}

static void test_nm_reconcile_nonconverged_unknown_refused(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nmf_running(f, "running:starting", "enptest0:unmanaged");
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "pcvbr0: "));
    g_assert_nonnull(strstr(error->message, NM_WHY_STARTING));
    g_assert_nonnull(strstr(error->message, NM_TEST_GUIDE_TITLE));
    g_clear_error(&error);
    g_assert_null(warnings);
    g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    _nmf_free(f);
}

static void test_nm_reconcile_converged_warns_only(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nm_recon_kernel(f, "pcvbr0", "enptest0", TRUE);
    _nmf_running(f, "running:started", "enptest0:connected (externally)");
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_true(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_no_error(error);
    g_assert_nonnull(warnings);
    g_assert_nonnull(strstr(warnings, "pcvbr0: "));
    g_assert_nonnull(strstr(warnings, "'enptest0'"));
    g_assert_nonnull(strstr(warnings, NM_WHY_MANAGED "connected (externally)')"));
    g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    g_free(warnings);

    _nmf_running(f, "running:started", "enptest0:unmanaged");
    g_assert_true(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_no_error(error);
    g_assert_null(warnings);
    _nmf_free(f);
}

static void _nm_reconcile_two_bridges(gboolean managed_first)
{
    const gchar *refused_br = managed_first ? "pcvbr0" : "pcvbr1";
    const gchar *refused_if = managed_first ? "enptest0" : "enptest1";
    const gchar *restored_br = managed_first ? "pcvbr1" : "pcvbr0";
    const gchar *restored_if = managed_first ? "enptest1" : "enptest0";
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _pb_fixture_create(f->sysroot, f->procroot, "enptest1");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nm_recon_state(f, "pcvbr1", "enptest1");
    gchar *devices = g_strdup_printf("%s:disconnected\n%s:unmanaged", refused_if, restored_if);
    _nmf_running(f, "running:started", devices);

    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_nonnull(error);
    gchar *refused_head = g_strconcat(refused_br, ": ", NULL);
    gchar *restored_head = g_strconcat(restored_br, ": ", NULL);
    g_assert_nonnull(strstr(error->message, refused_head));
    g_assert_null(strstr(error->message, restored_head));
    g_clear_error(&error);
    g_assert_null(warnings);

    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(f->iplog, &commands, NULL, NULL));
    gchar *add = g_strdup_printf("link add name %s type bridge", restored_br);
    gchar *bind = g_strdup_printf("link set %s master %s", restored_if, restored_br);
    g_assert_nonnull(strstr(commands, add));
    g_assert_nonnull(strstr(commands, bind));
    g_assert_null(strstr(commands, refused_br));
    g_assert_null(strstr(commands, refused_if));
    g_free(bind); g_free(add); g_free(commands);
    g_free(restored_head); g_free(refused_head); g_free(devices);
    _nmf_free(f);
}

static void test_nm_reconcile_refusal_does_not_block_others(void)
{
    _nm_reconcile_two_bridges(TRUE);
    _nm_reconcile_two_bridges(FALSE);
}

static void test_nm_reconcile_one_query_per_pass(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _pb_fixture_create(f->sysroot, f->procroot, "enptest1");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nm_recon_state(f, "pcvbr1", "enptest1");
    _nmf_running(f, "running:started", "enptest0:unmanaged\nenptest1:unmanaged");
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_true(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_no_error(error);
    g_assert_null(warnings);
    _nmf_assert_calls(f, "EAGD");
    _nmf_free(f);
}

static void test_nm_reconcile_garbage_general_two_bridges(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _pb_fixture_create(f->sysroot, f->procroot, "enptest1");
    _nm_recon_state(f, "pcvbr0", "enptest0");
    _nm_recon_state(f, "pcvbr1", "enptest1");
    _nmf_running(f, "garbage", "enptest0:unmanaged\nenptest1:unmanaged");
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_false(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_nonnull(error);
    g_assert_nonnull(strstr(error->message, "pcvbr0: "));
    g_assert_nonnull(strstr(error->message, "pcvbr1: "));
    g_assert_nonnull(strstr(error->message, NM_WHY_UNREAD));
    g_clear_error(&error);
    g_assert_null(warnings);
    g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
    _nmf_assert_calls(f, "EAG");
    _nmf_free(f);
}

static void test_nm_reconcile_shared_spawns_no_nm(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "enptest0:connected");
    g_assert_cmpint(g_mkdir_with_parents(f->state, 0700), ==, 0);
    gchar *record = g_build_filename(f->state, "pcvbr0.json", NULL);
    _pb_write(record,
        "{\"schema_version\":2,\"kind\":\"physical-bridge\",\"phase\":\"active\",\"bridge\":\"pcvbr0\","
        "\"mode\":\"bridge\",\"uplink_mode\":\"shared\",\"physical_if\":\"enptest0\","
        "\"physical_mac\":\"02:44:00:00:00:01\",\"mtu\":1500,\"physical_was_up\":true,"
        "\"promisc_was_on\":false,\"portal_bridge_if\":\"pcvsb0\",\"portal_if\":\"pcvsp0\","
        "\"bpf_sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\","
        "\"generation\":1}\n");
    GError *error = NULL;
    gchar *warnings = NULL;
    gboolean ok = pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error);
    if (!ok) {
        g_assert_nonnull(error);
        g_assert_nonnull(strstr(error->message, "pcvbr0: "));
        g_assert_null(strstr(error->message, "desired state"));
    }
    g_clear_error(&error);
    g_assert_null(warnings);
    _nmf_assert_calls(f, "");
    g_free(warnings); g_free(record);
    _nmf_free(f);
}

static void test_nm_reconcile_no_dedicated_no_query(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "enptest0:connected");
    g_assert_cmpint(g_mkdir_with_parents(f->state, 0700), ==, 0);
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_true(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_no_error(error);
    g_assert_null(warnings);
    _nmf_assert_calls(f, "");
    _nmf_free(f);
}

static void test_nm_reconcile_drift_before_nm(void)
{
    for (gint converged = 0; converged < 2; converged++) {
        NmFake *f = _nmf_new();
        _nmf_with_net(f, "enptest0");
        _nm_recon_state(f, "pcvbr0", "enptest0");
        if (converged) _nm_recon_kernel(f, "pcvbr0", "enptest0", TRUE);
        _nm_recon_default_route(f, "enptest0");
        _nmf_running(f, "running:started", "enptest0:connected");
        GError *error = NULL;
        gchar *warnings = NULL;
        g_assert_false(pcv_network_reconcile_physical_bridges_at(
            f->state, f->sysroot, f->procroot, &warnings, &error));
        g_assert_nonnull(error);
        g_assert_nonnull(strstr(error->message, "default route"));
        g_assert_null(strstr(error->message, "NetworkManager"));
        g_clear_error(&error);
        g_assert_null(warnings);
        g_assert_false(g_file_test(f->iplog, G_FILE_TEST_EXISTS));
        _nmf_assert_calls(f, "");
        _nmf_free(f);
    }
}

static void _nm_delete_not_port_case(gboolean was_up)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(f->state, "pcvbr0", "enptest0", 1500, was_up, &error));
    g_assert_no_error(error);
    gchar *record = g_build_filename(f->state, "pcvbr0.json", NULL);

    g_assert_true(pcv_network_physical_bridge_delete_at("pcvbr0", f->sysroot, f->state, &error));
    g_assert_no_error(error);
    g_assert_false(g_file_test(record, G_FILE_TEST_EXISTS));
    gchar *commands = NULL;
    if (g_file_get_contents(f->iplog, &commands, NULL, NULL)) {
        g_assert_null(strstr(commands, "link set dev enptest0 down"));
        g_assert_null(strstr(commands, "link set dev enptest0 up"));
        g_assert_null(strstr(commands, "nomaster"));
        g_assert_null(strstr(commands, "enptest0"));
    }
    g_free(commands); g_free(record);
    _nmf_free(f);
}

static void test_nm_delete_not_port_keeps_admin_state(void)
{
    _nm_delete_not_port_case(FALSE);
    _nm_delete_not_port_case(TRUE);
}

static void test_nm_delete_spawns_no_nm(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "enptest0:connected");
    gchar *master = g_build_filename(f->sysroot, "enptest0", "master", NULL);
    g_assert_cmpint(symlink("../../pcvbr0", master), ==, 0);
    GError *error = NULL;
    g_assert_true(pcv_network_physical_state_save_at(f->state, "pcvbr0", "enptest0", 1500, FALSE, &error));
    g_assert_no_error(error);

    g_assert_true(pcv_network_physical_bridge_delete_at("pcvbr0", f->sysroot, f->state, &error));
    g_assert_no_error(error);
    gchar *commands = NULL;
    g_assert_true(g_file_get_contents(f->iplog, &commands, NULL, NULL));
    g_assert_nonnull(strstr(commands, "link set enptest0 nomaster"));
    g_assert_nonnull(strstr(commands, "link set dev enptest0 down"));
    _nmf_assert_calls(f, "");
    g_free(commands); g_free(master);
    _nmf_free(f);
}

static void test_nm_lifecycle_never_writes(void)
{
    NmFake *f = _nmf_new();
    _nmf_with_net(f, "enptest0");
    _nmf_running(f, "running:started", "eno1:connected\nenptest0:unmanaged");
    GError *error = NULL;
    gchar *warnings = NULL;
    g_assert_true(pcv_network_physical_bridge_create_at(
        "pcvbr0", "enptest0", 1500, f->sysroot, f->procroot, f->state, &error));
    g_assert_no_error(error);
    _nm_recon_kernel(f, "pcvbr0", "enptest0", TRUE);
    g_assert_true(pcv_network_reconcile_physical_bridges_at(
        f->state, f->sysroot, f->procroot, &warnings, &error));
    g_assert_no_error(error);
    g_assert_null(warnings);
    g_assert_true(pcv_network_physical_bridge_delete_at("pcvbr0", f->sysroot, f->state, &error));
    g_assert_no_error(error);

    _nmf_assert_calls(f, "EAGDEAGD");
    gchar *dropin_dir = g_strconcat(f->state, ".nm-conf.d", NULL);
    g_assert_false(g_file_test(dropin_dir, G_FILE_TEST_EXISTS));
    GDir *root = g_dir_open(f->nm_root, 0, NULL);
    g_assert_nonnull(root);
    g_assert_null(g_dir_read_name(root));
    g_dir_close(root);
    g_free(dropin_dir);
    _nmf_free(f);
}




static void test_host_baseline_ip_parser(void)
{
    const gchar *addresses =
        "["
        "{\"ifname\":\"eno2\",\"operstate\":\"UP\",\"mtu\":1500,"
          "\"link_type\":\"ether\",\"parentbus\":\"pci\","
          "\"address\":\"02:00:00:00:00:02\",\"flags\":[\"UP\",\"LOWER_UP\"],"
          "\"addr_info\":[{\"family\":\"inet\",\"local\":\"198.51.100.20\",\"prefixlen\":24}]},"
        "{\"ifname\":\"eno1\",\"operstate\":\"UP\",\"mtu\":9000,"
          "\"link_type\":\"ether\",\"parentbus\":\"pci\","
          "\"address\":\"02:00:00:00:00:01\",\"flags\":[\"UP\",\"LOWER_UP\"],"
          "\"addr_info\":[{\"family\":\"inet\",\"local\":\"192.0.2.53\",\"prefixlen\":24}]},"
        "{\"ifname\":\"pcvnat0\",\"operstate\":\"DOWN\",\"mtu\":1500,"
          "\"link_type\":\"ether\",\"linkinfo\":{\"info_kind\":\"bridge\"},"
          "\"address\":\"02:00:00:00:78:01\",\"flags\":[\"UP\"],"
          "\"addr_info\":[{\"family\":\"inet\",\"local\":\"10.78.0.1\",\"prefixlen\":24}]},"
        "{\"ifname\":\"vnet0\",\"operstate\":\"UNKNOWN\",\"mtu\":1500,"
          "\"master\":\"pcvnat0\",\"link_type\":\"ether\","
          "\"address\":\"fe:54:00:00:00:10\",\"flags\":[\"UP\",\"LOWER_UP\"],"
          "\"addr_info\":[]}"
        "]";
    const gchar *routes =
        "["
        "{\"dst\":\"default\",\"gateway\":\"198.51.100.1\",\"dev\":\"eno2\","
          "\"prefsrc\":\"198.51.100.20\",\"metric\":200,\"protocol\":\"static\",\"flags\":[]},"
        "{\"dst\":\"default\",\"gateway\":\"192.0.2.1\",\"dev\":\"eno1\","
          "\"prefsrc\":\"192.0.2.53\",\"metric\":101,\"protocol\":\"dhcp\",\"flags\":[]},"
        "{\"dst\":\"10.78.0.0/24\",\"dev\":\"pcvnat0\",\"prefsrc\":\"10.78.0.1\","
          "\"protocol\":\"kernel\",\"scope\":\"link\",\"flags\":[\"linkdown\"]},"
        "{\"dst\":\"192.0.2.0/24\",\"dev\":\"eno1\",\"prefsrc\":\"192.0.2.53\","
          "\"metric\":101,\"protocol\":\"kernel\",\"scope\":\"link\",\"flags\":[]}"
        "]";
    GError *error = NULL;
    JsonObject *baseline = pcv_network_host_baseline_parse_ip(addresses, routes, &error);
    g_assert_no_error(error);
    g_assert_nonnull(baseline);
    JsonObject *management = json_object_get_object_member(baseline, "management");
    g_assert_true(json_object_get_boolean_member(management, "available"));
    g_assert_cmpstr(json_object_get_string_member(management, "interface"), ==, "eno1");
    g_assert_cmpstr(json_object_get_string_member(management, "ipv4_cidr"), ==, "192.0.2.53/24");
    g_assert_cmpstr(json_object_get_string_member(management, "gateway"), ==, "192.0.2.1");
    g_assert_cmpint(json_object_get_int_member(management, "metric"), ==, 101);
    JsonArray *interfaces = json_object_get_array_member(baseline, "interfaces");
    g_assert_cmpuint(json_array_get_length(interfaces), ==, 4);
    JsonObject *vnet = json_array_get_object_element(interfaces, 3);
    g_assert_cmpstr(json_object_get_string_member(vnet, "master"), ==, "pcvnat0");
    g_assert_true(json_object_get_boolean_member(vnet, "carrier"));
    JsonArray *connected = json_object_get_array_member(baseline, "connected_cidrs");
    g_assert_cmpuint(json_array_get_length(connected), ==, 2);
    g_assert_cmpstr(json_array_get_string_element(connected, 0), ==, "10.78.0.0/24");
    JsonArray *parsed_routes = json_object_get_array_member(baseline, "routes");
    g_assert_true(json_object_get_boolean_member(
        json_array_get_object_element(parsed_routes, 2), "link_down"));
    json_object_unref(baseline);
}

static void test_host_baseline_ovs_parser(void)
{
    const gchar *bridges =
        "{\"headings\":[\"name\",\"ports\"],\"data\":["
        "[\"br-int\",[\"uuid\",\"aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa\"]],"
        "[\"br-provider\",[\"set\",[[\"uuid\",\"bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb\"],"
        "[\"uuid\",\"cccccccc-cccc-cccc-cccc-cccccccccccc\"]]]]]}";
    const gchar *ports =
        "{\"headings\":[\"_uuid\",\"name\"],\"data\":["
        "[[\"uuid\",\"aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa\"],\"br-int\"],"
        "[[\"uuid\",\"bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb\"],\"uplink0\"],"
        "[[\"uuid\",\"cccccccc-cccc-cccc-cccc-cccccccccccc\"],\"br-provider\"]]}";
    GError *error = NULL;
    JsonObject *inventory = pcv_network_host_baseline_parse_ovs(bridges, ports, &error);
    g_assert_no_error(error);
    g_assert_nonnull(inventory);
    g_assert_true(json_object_get_boolean_member(inventory, "available"));
    g_assert_false(json_object_get_boolean_member(inventory, "partial"));
    JsonArray *items = json_object_get_array_member(inventory, "bridges");
    g_assert_cmpuint(json_array_get_length(items), ==, 2);
    JsonObject *provider = json_array_get_object_element(items, 1);
    JsonArray *provider_ports = json_object_get_array_member(provider, "ports");
    g_assert_cmpuint(json_array_get_length(provider_ports), ==, 2);
    g_assert_cmpstr(json_array_get_string_element(provider_ports, 0), ==, "br-provider");
    g_assert_cmpstr(json_array_get_string_element(provider_ports, 1), ==, "uplink0");
    g_assert_true(json_object_get_boolean_member(provider, "ports_complete"));
    json_object_unref(inventory);
}

static void test_host_baseline_limits_are_visible(void)
{


    GString *addresses = g_string_new(
        "[{\"ifname\":\"many0\",\"operstate\":\"UP\",\"mtu\":1500,"
        "\"link_type\":\"ether\",\"flags\":[\"UP\"],\"addr_info\":[");
    for (guint i = 1; i <= 33; i++) {
        if (i > 1) g_string_append_c(addresses, ',');
        g_string_append_printf(addresses,
            "{\"family\":\"inet\",\"local\":\"10.0.0.%u\",\"prefixlen\":24}", i);
    }
    g_string_append(addresses, "]}]");
    GError *error = NULL;
    JsonObject *baseline = pcv_network_host_baseline_parse_ip(
        addresses->str, "[]", &error);
    g_assert_no_error(error);
    g_assert_nonnull(baseline);
    g_assert_true(json_object_get_boolean_member(baseline, "addresses_truncated"));
    JsonObject *interface = json_array_get_object_element(
        json_object_get_array_member(baseline, "interfaces"), 0);
    g_assert_cmpint(json_object_get_int_member(interface, "ipv4_source_count"), ==, 33);
    g_assert_true(json_object_get_boolean_member(interface, "ipv4_truncated"));
    g_assert_cmpuint(json_array_get_length(
        json_object_get_array_member(interface, "ipv4")), ==, 32);
    json_object_unref(baseline);
    g_string_free(addresses, TRUE);


    GString *bridges = g_string_new(
        "{\"headings\":[\"name\",\"ports\"],\"data\":[[\"br-many\",[\"set\",");
    g_string_append_c(bridges, '[');
    GString *ports = g_string_new(
        "{\"headings\":[\"_uuid\",\"name\"],\"data\":[");
    for (guint i = 0; i < 513; i++) {
        if (i > 0) {
            g_string_append_c(bridges, ',');
            g_string_append_c(ports, ',');
        }
        g_string_append_printf(bridges, "[\"uuid\",\"port-%03u\"]", i);
        g_string_append_printf(ports,
            "[[\"uuid\",\"port-%03u\"],\"p%03u\"]", i, i);
    }
    g_string_append(bridges, "]]]]}");
    g_string_append(ports, "]}");
    JsonObject *ovs = pcv_network_host_baseline_parse_ovs(
        bridges->str, ports->str, &error);
    g_assert_no_error(error);
    g_assert_nonnull(ovs);
    g_assert_true(json_object_get_boolean_member(ovs, "partial"));
    g_assert_true(json_object_get_boolean_member(ovs, "ports_truncated"));
    g_assert_cmpint(json_object_get_int_member(ovs, "port_source_count"), ==, 513);
    JsonObject *bridge = json_array_get_object_element(
        json_object_get_array_member(ovs, "bridges"), 0);
    g_assert_false(json_object_get_boolean_member(bridge, "ports_complete"));
    g_assert_true(json_object_get_boolean_member(bridge, "ports_truncated"));
    g_assert_cmpuint(json_array_get_length(
        json_object_get_array_member(bridge, "ports")), ==, 512);
    json_object_unref(ovs);
    g_string_free(bridges, TRUE);
    g_string_free(ports, TRUE);
}



extern void pcv_test_uds_response_reset(void);
extern const gchar *pcv_test_last_uds_response(void);

static void
network_info_reply(const gchar *params_json)
{
    g_autoptr(JsonParser) parser = json_parser_new();
    g_assert_true(json_parser_load_from_data(parser, params_json, -1, NULL));
    pcv_test_uds_response_reset();
    handle_network_info_request(json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL);
}

static void
test_network_info_rejects_unsafe_names(void)
{
    static const gchar *const bad[] = {
        "{\"bridge_name\":\"..\"}", "{\"bridge_name\":\".\"}", "{\"bridge_name\":\"-x\"}", "{\"bridge_name\":\"../../../etc\"}", "{\"bridge_name\":\"lo/../lo\"}",
        "{\"bridge_name\":\"a b\"}", "{\"bridge_name\":\"\"}", "{\"bridge_name\":\"abcdefghijklmnopq\"}",
        "{\"bridge_name\":7}", "{}",
    };
    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        network_info_reply(bad[i]);
        if (!strstr(pcv_test_last_uds_response(), "-32602"))
            g_error("%s: expected -32602, got %s", bad[i], pcv_test_last_uds_response());
    }

    static const gchar *const absent[] = { "{\"bridge_name\":\"pcv-nosuch0\"}", "{\"bridge_name\":\"pcvno9.10\"}" };
    for (gsize i = 0; i < G_N_ELEMENTS(absent); i++) {
        network_info_reply(absent[i]);
        if (!strstr(pcv_test_last_uds_response(), "Bridge not found"))
            g_error("%s: expected Bridge not found, got %s", absent[i], pcv_test_last_uds_response());
    }
}

static void
net_count_critical(const gchar *dom, GLogLevelFlags lvl, const gchar *msg, gpointer data)
{
    (void)dom; (void)lvl; (void)msg;
    g_atomic_int_inc((gint *)data);
}

static void
net_create_reject(const gchar *params_json, const gchar *want_msg, gint *crit)
{
    g_autoptr(JsonParser) in = json_parser_new();
    g_assert_true(json_parser_load_from_data(in, params_json, -1, NULL));
    pcv_test_uds_response_reset();
    guint h1 = g_log_set_handler(NULL, G_LOG_LEVEL_CRITICAL | G_LOG_FLAG_FATAL, net_count_critical, crit);
    guint h2 = g_log_set_handler("Json", G_LOG_LEVEL_CRITICAL | G_LOG_FLAG_FATAL, net_count_critical, crit);
    handle_network_create_request(json_node_get_object(json_parser_get_root(in)), "1", NULL, NULL);
    g_log_remove_handler(NULL, h1);
    g_log_remove_handler("Json", h2);
    g_autoptr(JsonParser) out = json_parser_new();
    g_assert_true(json_parser_load_from_data(out, pcv_test_last_uds_response(), -1, NULL));
    JsonObject *resp = json_node_get_object(json_parser_get_root(out));
    g_assert_true(json_object_has_member(resp, "error"));
    JsonObject *e = json_object_get_object_member(resp, "error");
    g_assert_cmpint(json_object_get_int_member(e, "code"), ==, PURE_RPC_ERR_INVALID_PARAMS);
    g_assert_cmpstr(json_object_get_string_member(e, "message"), ==, want_msg);
}

#define NET_BRIDGE_OK "\"bridge_name\":\"pcvtv6\",\"mode\":\"bridge\",\"physical_if\":\"eth9\"," \
                      "\"uplink_mode\":\"dedicated\",\"safety_ack\":\"dedicated-uplink\""

static void test_network_create_ipv6_prefix_non_string_bridge(void) {
    const gchar *values[] = { "1", "0", "1.5", "true", "false", "{}", "{\"p\":\"fd00::/64\"}", "[]", "[\"fd00::/64\"]" };
    gint crit = 0;
    for (gsize i = 0; i < G_N_ELEMENTS(values); i++) {
        g_autofree gchar *json = g_strdup_printf("{" NET_BRIDGE_OK ",\"ipv6_prefix\":%s}", values[i]);
        net_create_reject(json, "ipv6_prefix must be a string", &crit);
    }
    net_create_reject("{" NET_BRIDGE_OK ",\"ipv6_prefix\":\"fd00::/64\"}",
                      "bridge mode does not accept ipv6_prefix; the host bridge remains unnumbered", &crit);
    g_assert_cmpint(g_atomic_int_get(&crit), ==, 0);
}

static void test_network_create_ipv6_prefix_non_string_nat(void) {
    const gchar *values[] = { "64", "true", "{}", "[\"fd00::/64\"]" };
    gint crit = 0;
    for (gsize i = 0; i < G_N_ELEMENTS(values); i++) {
        g_autofree gchar *json = g_strdup_printf(
            "{\"bridge_name\":\"pcvtv6\",\"mode\":\"nat\",\"cidr\":\"10.250.0.1/24\",\"ipv6_prefix\":%s}", values[i]);
        net_create_reject(json, "ipv6_prefix must be a string", &crit);
    }
    g_assert_cmpint(g_atomic_int_get(&crit), ==, 0);
}

void test_network_register(void) {
    g_test_add_func("/network/info/rejects_unsafe_names", test_network_info_rejects_unsafe_names);
    g_test_add_func("/network/create/ipv6_prefix_non_string_bridge",
                    test_network_create_ipv6_prefix_non_string_bridge);
    g_test_add_func("/network/create/ipv6_prefix_non_string_nat",
                    test_network_create_ipv6_prefix_non_string_nat);
    g_test_add_func("/network/bridge_name/valid",    test_bridge_name_valid);
    g_test_add_func("/network/bridge_name/invalid",  test_bridge_name_invalid);
    g_test_add_func("/network/bridge_name/boundary", test_bridge_name_boundary);
    g_test_add_func("/network/mode_strings",         test_network_mode_strings);
                            
    g_test_add_func("/network/v4/ipv6_prefix/valid",      test_ipv6_prefix_valid);
    g_test_add_func("/network/v4/ipv6_prefix/injection",  test_ipv6_prefix_injection);
    g_test_add_func("/network/v8/mode_set_cidr",          test_mode_set_cidr_validation);
    g_test_add_func("/network/v10/bridge_pkill_traversal",test_bridge_name_pkill_traversal);
    g_test_add_func("/network/v11/iface_ip_vm",           test_v11_iface_ip_vm_validation);
    g_test_add_func("/network/v15/teardown_token_match",  test_firewall_teardown_token_match);
                                      
    g_test_add_func("/network/n8/bridge_mtu_read", test_n8_bridge_mtu_read);
    g_test_add_func("/network/physical/preflight_safe_default_route",
                    test_physical_preflight_safe_and_default_route);
    g_test_add_func("/network/physical/preflight_master_uncertain",
                    test_physical_preflight_rejects_master_and_uncertain);
    g_test_add_func("/network/physical/preflight_wireless_ipv6_loopback",
                    test_physical_preflight_rejects_wireless_ipv6_and_loopback);
    g_test_add_func("/network/physical/preflight_rejects_stacked_upper",
                    test_physical_preflight_rejects_stacked_upper);
    g_test_add_func("/network/physical/address_facts_fail_closed",
                    test_physical_address_facts_fail_closed);
    g_test_add_func("/network/shared/preflight_address_facts",
                    test_shared_preflight_and_address_facts);
    g_test_add_func("/network/physical/bridge_create_sync_rollback",
                    test_bridge_create_rolls_back_synchronously);
    g_test_add_func("/network/physical/generic_delete_refuses_host_uplink",
                    test_generic_delete_refuses_unmanaged_host_uplink);
    g_test_add_func("/network/physical/live_l3_mutation_guard",
                    test_live_l3_mutation_guard_blocks_physical_state_and_uplink);
    g_test_add_func("/network/physical/state_atomic_file",
                    test_physical_state_atomic_file);
    g_test_add_func("/network/physical/transaction_commits_state",
                    test_physical_transaction_commits_state);
    g_test_add_func("/network/physical/transaction_rolls_back_state_failure",
                    test_physical_transaction_rolls_back_state_failure);
    g_test_add_func("/network/physical/delete_restores_admin_removes_state",
                    test_physical_delete_restores_admin_and_removes_state);
    g_test_add_func("/network/physical/reconcile_idempotent_drift_closed",
                    test_physical_reconcile_idempotent_and_drift_closed);
    g_test_add_func("/network/physical/nm_view/table_rows", test_nm_view_table_rows);
    g_test_add_func("/network/physical/nm_view/row2_requires_both", test_nm_view_row2_requires_both);
    g_test_add_func("/network/physical/nm_view/unit_tokens_refused", test_nm_view_unit_tokens_refused);
    g_test_add_func("/network/physical/nm_view/general_not_started", test_nm_view_general_not_started);
    g_test_add_func("/network/physical/nm_view/exit_code_not_decisive",
                    test_nm_view_exit_code_not_decisive);
    g_test_add_func("/network/physical/nm_view/device_missing", test_nm_view_device_missing);
    g_test_add_func("/network/physical/nm_view/device_state_exact", test_nm_view_device_state_exact);
    g_test_add_func("/network/physical/nm_view/device_state_whitespace",
                    test_nm_view_device_state_whitespace);
    g_test_add_func("/network/physical/nm_view/lstat_other_errno", test_nm_view_lstat_other_errno);
    g_test_add_func("/network/physical/nm_view/budget_stops", test_nm_view_budget_stops);
    g_test_add_func("/network/physical/nm_view/budget_is_per_view", test_nm_view_budget_is_per_view);
    g_test_add_func("/network/physical/nm_view/budget_zero_no_spawn", test_nm_view_budget_zero_no_spawn);
    g_test_add_func("/network/physical/nm_view/reason_mapping", test_nm_view_reason_mapping);
    g_test_add_func("/network/physical/nm_view/only_read_argv", test_nm_view_only_read_argv);
    g_test_add_func("/network/physical/nm_view/real_samples", test_nm_view_real_samples);
    g_test_add_func("/network/physical/nm_create/refuses_managed", test_nm_create_refuses_managed);
    g_test_add_func("/network/physical/nm_create/allows_unmanaged", test_nm_create_allows_unmanaged);
    g_test_add_func("/network/physical/nm_create/refuses_unknown", test_nm_create_refuses_unknown);
    g_test_add_func("/network/physical/nm_create/preflight_first", test_nm_create_preflight_first);
    g_test_add_func("/network/physical/nm_create/not_installed", test_nm_create_not_installed);
    g_test_add_func("/network/physical/nm_reconcile/nonconverged_refused_no_bridge",
                    test_nm_reconcile_nonconverged_refused_no_bridge);
    g_test_add_func("/network/physical/nm_reconcile/nonconverged_refused_bridge_kept",
                    test_nm_reconcile_nonconverged_refused_bridge_kept);
    g_test_add_func("/network/physical/nm_reconcile/nonconverged_unknown_refused",
                    test_nm_reconcile_nonconverged_unknown_refused);
    g_test_add_func("/network/physical/nm_reconcile/converged_warns_only",
                    test_nm_reconcile_converged_warns_only);
    g_test_add_func("/network/physical/nm_reconcile/refusal_does_not_block_others",
                    test_nm_reconcile_refusal_does_not_block_others);
    g_test_add_func("/network/physical/nm_reconcile/one_query_per_pass",
                    test_nm_reconcile_one_query_per_pass);
    g_test_add_func("/network/physical/nm_reconcile/garbage_general_two_bridges",
                    test_nm_reconcile_garbage_general_two_bridges);
    g_test_add_func("/network/physical/nm_reconcile/shared_spawns_no_nm",
                    test_nm_reconcile_shared_spawns_no_nm);
    g_test_add_func("/network/physical/nm_reconcile/no_dedicated_no_query",
                    test_nm_reconcile_no_dedicated_no_query);
    g_test_add_func("/network/physical/nm_reconcile/drift_before_nm", test_nm_reconcile_drift_before_nm);
    g_test_add_func("/network/physical/nm_delete/not_port_keeps_admin_state",
                    test_nm_delete_not_port_keeps_admin_state);
    g_test_add_func("/network/physical/nm_delete/delete_spawns_no_nm", test_nm_delete_spawns_no_nm);
    g_test_add_func("/network/physical/nm_lifecycle_never_writes", test_nm_lifecycle_never_writes);
    g_test_add_func("/network/delete/requires_product_record", test_generic_delete_requires_product_record);
    g_test_add_func("/network/ovs/delete_judge", test_ovs_delete_judge);
    g_test_add_func("/network/qos/target_requires_product_record", test_qos_target_requires_product_record);
    g_test_add_func("/network/delete/failure_is_not_success_with_null_error", test_bridge_delete_failure_is_not_success_with_null_error);
    g_test_add_func("/network/host_baseline/ip_parser",
                    test_host_baseline_ip_parser);
    g_test_add_func("/network/host_baseline/ovs_parser",
                    test_host_baseline_ovs_parser);
    g_test_add_func("/network/host_baseline/limits_visible",
                    test_host_baseline_limits_are_visible);
}
