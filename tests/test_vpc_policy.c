                                                                                               
                                                                                               
                                                             
                                                             
                      
   
                          
                                                        
   
#include <glib.h>

#include "modules/network/vpc/vpc_policy_nft.h"

static PcvVpcPolicySnapshot *
sample_snapshot(void)
{
    PcvVpcPolicySnapshot *snapshot = pcv_vpc_policy_snapshot_new();
    PcvVpcPolicyVpc *nat = pcv_vpc_policy_vpc_new("vpc-a", "nat");
    PcvVpcPolicySubnet *web = pcv_vpc_policy_subnet_new(
        "subnet-web", "pcvsweb", "10.20.0.0/24", "10.20.0.1");
    PcvVpcPolicySubnet *db = pcv_vpc_policy_subnet_new(
        "subnet-db", "pcvsdb", "10.20.1.0/24", "10.20.1.1");
    g_ptr_array_add(web->attachments,
                    pcv_vpc_policy_attachment_new("10.20.0.10", "02:00:00:00:00:10"));
    g_ptr_array_add(nat->subnets, web);
    g_ptr_array_add(nat->subnets, db);
    g_ptr_array_add(snapshot->vpcs, nat);

    PcvVpcPolicyVpc *isolated = pcv_vpc_policy_vpc_new("vpc-b", "isolated");
    g_ptr_array_add(isolated->subnets, pcv_vpc_policy_subnet_new(
        "subnet-private", "pcvsprivate", "10.30.0.0/24", "10.30.0.1"));
    g_ptr_array_add(snapshot->vpcs, isolated);

    PcvVpcPolicyPublish *publish = pcv_vpc_policy_publish_new(
        "tcp", "192.0.2.10", 8443, "10.20.0.10", 443, "pcvsweb");
    g_ptr_array_add(publish->allowed_sources, g_strdup("198.51.100.0/24"));
    g_ptr_array_add(snapshot->publishes, publish);
    return snapshot;
}

static void
test_vpc_policy_cross_drop_precedes_nat_allow(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = sample_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    const gchar *same = strstr(script,
        "iifname \"pcvsweb\" oifname \"pcvsdb\" accept");
    const gchar *cross = strstr(script,
        "iifname @managed_ifaces oifname @managed_ifaces drop");
    const gchar *egress = strstr(script, "iifname \"pcvsweb\" accept");
    g_assert_nonnull(same); g_assert_nonnull(cross); g_assert_nonnull(egress);
    g_assert_true(same < cross);
    g_assert_true(cross < egress);
    g_assert_nonnull(strstr(script,
        "iifname \"pcvsprivate\" drop"));
}

static void
test_vpc_policy_source_guard_is_pair_bound(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = sample_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    g_assert_nonnull(strstr(script,
        "ibrname \"pcvsweb\" ether saddr 02:00:00:00:00:10 ip saddr 10.20.0.10 accept"));
    g_assert_nonnull(strstr(script,
        "ibrname \"pcvsweb\" ether saddr 02:00:00:00:00:10 ether type arp "
        "arp saddr ether 02:00:00:00:00:10 arp saddr ip 10.20.0.10 accept"));
}

static void
test_vpc_policy_source_guard_drops_everything_not_allowed(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = sample_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    g_auto(GStrv) lines = g_strsplit(script, "\n", -1);
    static const gchar *prefix = "add rule bridge pcv_vpc_guard source_guard ";
    guint guard_rules = 0;
    for (guint i = 0; lines[i]; i++) {
        if (!g_str_has_prefix(lines[i], prefix)) continue;
        guard_rules++;
        g_assert_true(g_str_has_prefix(lines[i] + strlen(prefix), "ibrname \""));
    }
    g_assert_cmpuint(guard_rules, >, 0);

    static const gchar *bridges[] = { "pcvsweb", "pcvsdb", "pcvsprivate" };
    for (guint b = 0; b < G_N_ELEMENTS(bridges); b++) {
        g_autofree gchar *scope = g_strdup_printf("%sibrname \"%s\" ", prefix, bridges[b]);
        g_autofree gchar *last_drop = g_strconcat(scope, "drop", NULL);
        g_autofree gchar *server_drop = g_strconcat(scope, "udp dport 68 drop", NULL);
        gint first_pair = -1, server = -1, last = -1, count = 0, final_at = -1;
        for (guint i = 0; lines[i]; i++) {
            if (!g_str_has_prefix(lines[i], scope)) continue;
            if (g_str_equal(lines[i], server_drop)) server = (gint)i;
            if (first_pair < 0 && strstr(lines[i], "ether saddr ")) first_pair = (gint)i;
            if (g_str_equal(lines[i], last_drop)) { final_at = (gint)i; count++; }
            last = (gint)i;
        }

        g_assert_cmpint(server, >=, 0);
        if (first_pair >= 0) g_assert_cmpint(server, <, first_pair);

        g_assert_cmpint(count, ==, 1);
        g_assert_cmpint(final_at, ==, last);
    }
}

static void
test_vpc_policy_publish_has_source_dnat_and_forward(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = sample_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    g_assert_nonnull(strstr(script,
        "ip daddr 192.0.2.10 ip saddr 198.51.100.0/24 tcp dport 8443 "
        "dnat ip to 10.20.0.10:443"));
    g_assert_nonnull(strstr(script,
        "oifname \"pcvsweb\" ip saddr 198.51.100.0/24 ip daddr 10.20.0.10 "
        "tcp dport 443 ct status dnat accept"));
}



static PcvVpcPolicySnapshot *
wildcard_publish_snapshot(void)
{
    PcvVpcPolicySnapshot *snapshot = sample_snapshot();
    PcvVpcPolicyPublish *wildcard = pcv_vpc_policy_publish_new(
        "udp", "0.0.0.0", 5353, "10.20.0.10", 53, "pcvsweb");
    g_ptr_array_add(wildcard->allowed_sources, g_strdup("10.0.0.0/8"));
    g_ptr_array_add(snapshot->publishes, wildcard);
    return snapshot;
}




static void
test_vpc_policy_publish_dnat_is_host_local_only(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = wildcard_publish_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    g_auto(GStrv) lines = g_strsplit(script, "\n", -1);
    guint dnat_lines = 0;
    for (guint i = 0; lines[i]; i++) {
        if (!g_str_has_prefix(lines[i], "add rule inet pcv_vpc prerouting "))
            continue;
        dnat_lines++;
        g_assert_true(g_str_has_prefix(lines[i],
            "add rule inet pcv_vpc prerouting iifname != @managed_ifaces "
            "fib daddr type local "));
    }
    g_assert_cmpuint(dnat_lines, ==, 2);
    g_assert_nonnull(strstr(script,
        "add rule inet pcv_vpc prerouting iifname != @managed_ifaces "
        "fib daddr type local ip saddr 10.0.0.0/8 udp dport 5353 "
        "dnat ip to 10.20.0.10:53\n"));
    g_assert_nonnull(strstr(script,
        "add rule inet pcv_vpc prerouting iifname != @managed_ifaces "
        "fib daddr type local ip daddr 192.0.2.10 ip saddr 198.51.100.0/24 "
        "tcp dport 8443 dnat ip to 10.20.0.10:443\n"));
}




static void
test_vpc_policy_publish_accept_follows_cross_drop(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = wildcard_publish_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    const gchar *cross = strstr(script,
        "add rule inet pcv_vpc forward iifname @managed_ifaces oifname @managed_ifaces drop\n");
    const gchar *publish_accept = strstr(script, "ct status dnat accept");
    const gchar *target_drop = strstr(script,
        "add rule inet pcv_vpc forward oifname \"pcvsweb\" drop\n");
    g_assert_nonnull(cross);
    g_assert_nonnull(publish_accept);
    g_assert_nonnull(target_drop);
    g_assert_true(cross < publish_accept);
    g_assert_true(publish_accept < target_drop);

    g_autoptr(PcvVpcPolicySnapshot) ovn = pcv_vpc_policy_snapshot_new();
    PcvVpcPolicyVpc *vpc = pcv_vpc_policy_vpc_new("vpc-ovn", "nat");
    g_free(vpc->backend);
    vpc->backend = g_strdup("ovn");
    vpc->edge_interface = g_strdup("pcve12345678901");
    g_ptr_array_add(ovn->vpcs, vpc);
    PcvVpcPolicyPublish *edge = pcv_vpc_policy_publish_new(
        "tcp", "0.0.0.0", 8080, "10.90.0.10", 80, "pcve12345678901");
    g_ptr_array_add(edge->allowed_sources, g_strdup("192.168.0.0/16"));
    g_ptr_array_add(ovn->publishes, edge);
    g_autofree gchar *ovn_script = pcv_vpc_policy_build_script(ovn);
    const gchar *ovn_cross = strstr(ovn_script,
        "add rule inet pcv_vpc forward iifname @managed_ifaces oifname @managed_ifaces drop\n");
    const gchar *ovn_accept = strstr(ovn_script,
        "oifname \"pcve12345678901\" ip saddr 192.168.0.0/16 ip daddr 10.90.0.10 "
        "tcp dport 80 ct status dnat accept");
    const gchar *ovn_drop = strstr(ovn_script,
        "add rule inet pcv_vpc forward oifname \"pcve12345678901\" drop\n");
    g_assert_nonnull(ovn_cross);
    g_assert_nonnull(ovn_accept);
    g_assert_nonnull(ovn_drop);
    g_assert_true(ovn_cross < ovn_accept);
    g_assert_true(ovn_accept < ovn_drop);
    g_assert_nonnull(strstr(ovn_script,
        "prerouting iifname != @managed_ifaces fib daddr type local "
        "ip saddr 192.168.0.0/16 tcp dport 8080 dnat ip to 10.90.0.10:80\n"));
}

static void
test_vpc_policy_nat_rejects_unsolicited_inbound(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = sample_snapshot();
    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    const gchar *published = strstr(script,
        "oifname \"pcvsweb\" ip saddr 198.51.100.0/24");
    const gchar *established = strstr(script,
        "oifname \"pcvsweb\" ct state established,related accept");
    const gchar *drop = strstr(script,
        "oifname \"pcvsweb\" drop");
    g_assert_nonnull(published);
    g_assert_nonnull(established);
    g_assert_nonnull(drop);
    g_assert_true(published < drop);
    g_assert_true(established < drop);
}

static void
test_vpc_policy_ovn_uses_host_edge_without_linux_bridge_guard(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = pcv_vpc_policy_snapshot_new();
    PcvVpcPolicyVpc *vpc = pcv_vpc_policy_vpc_new("vpc-ovn", "nat");
    g_free(vpc->backend);
    vpc->backend = g_strdup("ovn");
    vpc->edge_interface = g_strdup("pcve12345678901");
    PcvVpcPolicySubnet *subnet = pcv_vpc_policy_subnet_new(
        "subnet-ovn", NULL, "10.90.0.0/24", "10.90.0.1");
    g_free(subnet->backend);
    subnet->backend = g_strdup("ovn");
    g_ptr_array_add(vpc->subnets, subnet);
    g_ptr_array_add(snapshot->vpcs, vpc);

    g_autofree gchar *script = pcv_vpc_policy_build_script(snapshot);
    g_assert_nonnull(strstr(script,
        "add element inet pcv_vpc managed_ifaces { \"pcve12345678901\" }"));
    g_assert_nonnull(strstr(script,
        "add rule inet pcv_vpc input iifname \"pcve12345678901\" drop"));
    g_assert_nonnull(strstr(script,
        "iifname \"pcve12345678901\" accept"));
    g_assert_nonnull(strstr(script,
        "ip saddr 10.90.0.0/24 oifname != @managed_ifaces masquerade"));
    g_assert_null(strstr(script, "ibrname \"pcve12345678901\""));
    g_assert_null(strstr(script, "iifname \"(null)\""));
}

static void
test_vpc_quarantine_drops_both_directions(void)
{
    g_autoptr(GPtrArray) bridges = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(bridges, g_strdup("pcvsdead"));
    g_autofree gchar *script = pcv_vpc_policy_build_quarantine_script(bridges);
    g_assert_nonnull(strstr(script, "input iifname \"pcvsdead\" drop"));
    g_assert_nonnull(strstr(script, "forward iifname \"pcvsdead\" drop"));
    g_assert_nonnull(strstr(script, "forward oifname \"pcvsdead\" drop"));
}

                                                                    
                                         
static void
test_vpc_policy_uses_legacy_compatible_table_replace(void)
{
    g_autoptr(PcvVpcPolicySnapshot) snapshot = sample_snapshot();
    g_autofree gchar *full = pcv_vpc_policy_build_script(snapshot);
    g_assert_null(strstr(full, "destroy table"));
    const gchar *first_add = strstr(full, "add table inet pcv_vpc\n");
    const gchar *delete = first_add
        ? strstr(first_add, "delete table inet pcv_vpc\n") : NULL;
    const gchar *replacement_add = delete
        ? strstr(delete + 1, "add table inet pcv_vpc\n") : NULL;
    g_assert_nonnull(first_add);
    g_assert_nonnull(delete);
    g_assert_nonnull(replacement_add);
    g_assert_true(first_add < delete && delete < replacement_add);

    g_autoptr(GPtrArray) bridges = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(bridges, g_strdup("pcvsdead"));
    g_autofree gchar *quarantine = pcv_vpc_policy_build_quarantine_script(bridges);
    g_assert_null(strstr(quarantine, "destroy table"));
    g_assert_true(g_str_has_prefix(quarantine,
        "add table inet pcv_vpc_quarantine\n"
        "delete table inet pcv_vpc_quarantine\n"
        "add table inet pcv_vpc_quarantine\n"));
}

void
test_vpc_policy_register(void)
{
    g_test_add_func("/vpc/policy/cross_drop_order", test_vpc_policy_cross_drop_precedes_nat_allow);
    g_test_add_func("/vpc/policy/source_guard", test_vpc_policy_source_guard_is_pair_bound);
    g_test_add_func("/vpc/policy/source_guard_default_drop", test_vpc_policy_source_guard_drops_everything_not_allowed);
    g_test_add_func("/vpc/policy/service_publish", test_vpc_policy_publish_has_source_dnat_and_forward);
    g_test_add_func("/vpc/policy/service_publish_host_local_only",
                    test_vpc_policy_publish_dnat_is_host_local_only);
    g_test_add_func("/vpc/policy/service_publish_after_cross_drop",
                    test_vpc_policy_publish_accept_follows_cross_drop);
    g_test_add_func("/vpc/policy/nat_inbound_default_drop", test_vpc_policy_nat_rejects_unsolicited_inbound);
    g_test_add_func("/vpc/policy/ovn_host_edge",
                    test_vpc_policy_ovn_uses_host_edge_without_linux_bridge_guard);
    g_test_add_func("/vpc/policy/quarantine", test_vpc_quarantine_drops_both_directions);
    g_test_add_func("/vpc/policy/legacy_table_replace",
                    test_vpc_policy_uses_legacy_compatible_table_replace);
}
