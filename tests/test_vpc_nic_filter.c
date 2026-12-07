                                                                                                             
                                                                                                  
                                                                       
   
                              
                                                        
   
#include <glib.h>
#include <string.h>

#include "modules/network/vpc/vpc_model.h"
#include "modules/network/vpc/vpc_nic_filter.h"

#define MAC "02:aa:00:00:00:01"
#define IP "10.20.0.10"

static gchar *
domain_with(const gchar *children)
{
    return g_strdup_printf(
        "<domain type='kvm'><name>v</name><devices>"
        "<interface type='bridge'><mac address='02:aa:00:00:00:09'/><source bridge='br0'/>"
        "<filterref filter='no-mac-spoofing'/></interface>"
        "<interface type='bridge'><mac address='" MAC "'/><source bridge='pcvs1'/><model type='virtio'/>%s</interface>"
        "</devices></domain>", children);
}

static void
expect_state(const gchar *children, PcvVpcFilterState want, const gchar *want_filter)
{
    g_autofree gchar *xml = domain_with(children);
    g_autofree gchar *filter = NULL;
    g_assert_cmpint(pcv_vpc_nic_filter_state(xml, MAC, IP, NULL, &filter), ==, want);
    g_assert_cmpstr(filter, ==, want_filter);
}

static void
test_state_expected_and_absent(void)
{
    expect_state("<filterref filter='clean-traffic'><parameter name='IP' value='" IP "'/></filterref>",
                 PCV_VPC_FILTER_EXPECTED, "clean-traffic");
                                                     
    expect_state("", PCV_VPC_FILTER_ABSENT, NULL);
}

                                                                           
                                          
static void
test_state_foreign(void)
{
    static const gchar *cases[] = {
        "<filterref filter='clean-traffic'/>",
        "<filterref filter='clean-traffic'><parameter name='IP' value='10.20.0.11'/></filterref>",
        "<filterref filter='clean-traffic'><parameter name='IP' value='" IP "'/><parameter name='IP' value='10.20.0.11'/></filterref>",
        "<filterref filter='clean-traffic'><parameter name='IP' value='" IP "'/><parameter name='IP' value='" IP "'/></filterref>",
        "<filterref filter='clean-traffic'><parameter name='IP' value='" IP "'/><parameter name='CTRL_IP_LEARNING' value='any'/></filterref>",
        "<filterref filter='clean-traffic'><parameter name='ip' value='" IP "'/></filterref>",
        "<filterref filter='no-mac-spoofing'><parameter name='IP' value='" IP "'/></filterref>",
        "<filterref><parameter name='IP' value='" IP "'/></filterref>",
        "<filterref filter='clean-traffic'><parameter name='IP' value='" IP "'/></filterref><filterref filter='allow-arp'/>",
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_autofree gchar *xml = domain_with(cases[i]);
        PcvVpcFilterState got = pcv_vpc_nic_filter_state(xml, MAC, IP, NULL, NULL);
        if (got != PCV_VPC_FILTER_FOREIGN)
            g_error("case %u: state %d", i, got);
    }
}

static void
test_state_error(void)
{
    g_assert_cmpint(pcv_vpc_nic_filter_state("<domain><devices>", MAC, IP, NULL, NULL), ==, PCV_VPC_FILTER_ERROR);
    g_autofree gchar *xml = domain_with("");
    g_assert_cmpint(pcv_vpc_nic_filter_state(xml, "02:aa:00:00:00:77", IP, NULL, NULL), ==, PCV_VPC_FILTER_ERROR);
}

                                                                                   
static void
test_augment_keeps_everything(void)
{
    static const gchar *kept =
        "<target dev='vnet7'/><alias name='net0'/><mtu size='1400'/><boot order='2'/>"
        "<bandwidth><inbound average='1000'/></bandwidth><link state='up'/>"
        "<address type='pci' domain='0x0000' bus='0x01' slot='0x00' function='0x0'/>";
    g_autofree gchar *xml = domain_with(kept);
    g_autofree gchar *iface = NULL;
    g_assert_cmpint(pcv_vpc_nic_filter_state(xml, MAC, IP, &iface, NULL), ==, PCV_VPC_FILTER_ABSENT);
    g_assert_nonnull(iface);
    g_autofree gchar *out = pcv_vpc_nic_filter_augment(iface, IP);
    g_assert_nonnull(out);
    static const gchar *pieces[] = {
        "type=\"bridge\"", "<mac address=\"" MAC "\"/>", "<source bridge=\"pcvs1\"/>", "<model type=\"virtio\"/>",
        "<target dev=\"vnet7\"/>", "<alias name=\"net0\"/>", "<mtu size=\"1400\"/>", "<boot order=\"2\"/>",
        "<inbound average=\"1000\"/>", "<link state=\"up\"/>",
        "<address type=\"pci\" domain=\"0x0000\" bus=\"0x01\" slot=\"0x00\" function=\"0x0\"/>",
        "<filterref filter=\"clean-traffic\"><parameter name=\"IP\" value=\"" IP "\"/></filterref>",
    };
    for (guint i = 0; i < G_N_ELEMENTS(pieces); i++)
        if (!strstr(out, pieces[i]))
            g_error("missing %s in %s", pieces[i], out);
    g_autofree gchar *wrapped = g_strdup_printf("<domain><devices>%s</devices></domain>", out);
    g_assert_cmpint(pcv_vpc_nic_filter_state(wrapped, MAC, IP, NULL, NULL), ==, PCV_VPC_FILTER_EXPECTED);
    g_assert_null(pcv_vpc_nic_filter_augment(iface, "10.20.0.10'/><x"));
    g_assert_null(pcv_vpc_nic_filter_augment("<disk/>", IP));
}

static void
test_linux_builder_declares_filter(void)
{
    g_autofree gchar *xml = pcv_vpc_interface_xml(MAC, "pcvs1", 1500, IP);
    g_assert_nonnull(xml);
    g_assert_nonnull(strstr(xml, "<filterref filter='clean-traffic'><parameter name='IP' value='" IP "'/></filterref>"));
    g_autofree gchar *wrapped = g_strdup_printf("<domain><devices>%s</devices></domain>", xml);
    g_assert_cmpint(pcv_vpc_nic_filter_state(wrapped, MAC, IP, NULL, NULL), ==, PCV_VPC_FILTER_EXPECTED);
    static const gchar *bad[] = { "", "10.20.0", "10.20.0.256", "10.20.0.10 ", "fd00::1", "10.20.0.10'/>" };
    for (guint i = 0; i < G_N_ELEMENTS(bad); i++)
        g_assert_null(pcv_vpc_interface_xml(MAC, "pcvs1", 1500, bad[i]));
    g_assert_null(pcv_vpc_interface_xml(MAC, "pcvs1", 1500, NULL));
    g_autofree gchar *ovn = pcv_vpc_ovn_interface_xml(MAC, "pcvp-1", 0);
    g_assert_null(strstr(ovn, "filterref"));
}

void
test_vpc_nic_filter_register(void)
{
    g_test_add_func("/vpc/nicfilter/state_expected_absent", test_state_expected_and_absent);
    g_test_add_func("/vpc/nicfilter/state_foreign", test_state_foreign);
    g_test_add_func("/vpc/nicfilter/state_error", test_state_error);
    g_test_add_func("/vpc/nicfilter/augment_keeps_everything", test_augment_keeps_everything);
    g_test_add_func("/vpc/nicfilter/linux_builder", test_linux_builder_declares_filter);
}
