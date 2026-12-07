                           
                                                                                 
                                                      
  
                       
                                                                    
#include "sriov_domain_pci.h"
#include "utils/pcv_spawn.h"
#include "utils/pcv_log.h"
#include <string.h>
#include <libxml/parser.h>
#include <libxml/tree.h>

#define SRIOV_LOG_DOM    "sriov_manager"

                                                      
                                                         
                                
static xmlNodePtr
_sriov_xml_child(xmlNodePtr parent, const gchar *name)
{
    for (xmlNodePtr node = parent ? parent->children : NULL;
         node; node = node->next) {
        if (node->type == XML_ELEMENT_NODE &&
            xmlStrEqual(node->name, (const xmlChar *)name))
            return node;
    }
    return NULL;
}

                                                 
                                             
                                                            
                                             
static gboolean
_sriov_xml_pci_prop(xmlNodePtr node, const gchar *name,
                    guint max_value, guint *value_out)
{
    xmlChar *raw = xmlGetProp(node, (const xmlChar *)name);
    if (!raw)
        return FALSE;

    errno = 0;
    gchar *end = NULL;
    const gchar *text = (const gchar *)raw;
    guint base = (g_str_has_prefix(text, "0x") ||
                  g_str_has_prefix(text, "0X")) ? 16 : 10;
    guint64 value = g_ascii_strtoull(text, &end, base);
    gboolean ok = errno == 0 && end != (gchar *)raw && *end == '\0' &&
                  value <= max_value;
    if (ok)
        *value_out = (guint)value;
    xmlFree(raw);
    return ok;
}

                           
                                                                   
                                                          
                                            
                                                                    
                                                         
  
                       
                                              
                                            
static gboolean
_sriov_domain_xml_has_pci(const gchar *xml,
                          guint domain, guint bus, guint slot, guint function,
                          gboolean *present_out, GError **error)
{
    g_return_val_if_fail(present_out != NULL, FALSE);
    *present_out = FALSE;

    if (!xml || !*xml) {
        g_set_error(error, g_quark_from_static_string("sriov"), 12,
                    "libvirt returned empty domain XML");
        return FALSE;
    }

    xmlDocPtr doc = xmlReadMemory(xml, (gint)strlen(xml),
                                  "pcv-sriov-domain.xml", NULL,
                                  XML_PARSE_NONET | XML_PARSE_NOERROR |
                                  XML_PARSE_NOWARNING);
    if (!doc) {
        g_set_error(error, g_quark_from_static_string("sriov"), 12,
                    "libvirt returned malformed domain XML");
        return FALSE;
    }

    xmlNodePtr root = xmlDocGetRootElement(doc);
    if (!root || !xmlStrEqual(root->name, (const xmlChar *)"domain")) {
        xmlFreeDoc(doc);
        g_set_error(error, g_quark_from_static_string("sriov"), 12,
                    "libvirt domain XML has no <domain> root");
        return FALSE;
    }

    xmlNodePtr devices = _sriov_xml_child(root, "devices");
    for (xmlNodePtr hostdev = devices ? devices->children : NULL;
         hostdev; hostdev = hostdev->next) {
        if (hostdev->type != XML_ELEMENT_NODE ||
            !xmlStrEqual(hostdev->name, (const xmlChar *)"hostdev"))
            continue;

        xmlChar *type = xmlGetProp(hostdev, (const xmlChar *)"type");
        gboolean is_pci = type &&
                          xmlStrEqual(type, (const xmlChar *)"pci");
        xmlFree(type);
        if (!is_pci)
            continue;

        xmlNodePtr source = _sriov_xml_child(hostdev, "source");
        xmlNodePtr address = _sriov_xml_child(source, "address");
        guint got_domain = 0, got_bus = 0, got_slot = 0, got_function = 0;
        if (!address ||
            !_sriov_xml_pci_prop(address, "domain", 0xffff, &got_domain) ||
            !_sriov_xml_pci_prop(address, "bus", 0xff, &got_bus) ||
            !_sriov_xml_pci_prop(address, "slot", 0x1f, &got_slot) ||
            !_sriov_xml_pci_prop(address, "function", 0x7, &got_function))
            continue;

        if (got_domain == domain && got_bus == bus && got_slot == slot &&
            got_function == function) {
            *present_out = TRUE;
            break;
        }
    }

    xmlFreeDoc(doc);
    return TRUE;
}

                                                  
                                                  
                                                                   
gboolean
pcv_sriov_live_domain_has_pci(const gchar *virsh_path, const gchar *vm_name,
                           guint domain, guint bus, guint slot, guint function,
                           gboolean *present_out, GError **error)
{
    const gchar *argv[] = {virsh_path, "dumpxml", "--", vm_name, NULL};
    gchar *stdout_text = NULL;
    gchar *stderr_text = NULL;
    GError *local_error = NULL;
    gboolean ok = pcv_spawn_sync(argv, &stdout_text, &stderr_text,
                                 &local_error);
    if (!ok) {
        PCV_LOG_WARN(SRIOV_LOG_DOM, "virsh dumpxml failed for '%s': %s",
                     vm_name, stderr_text ? stderr_text : "(null)");
        if (error && local_error)
            g_propagate_error(error, local_error);
        else
            g_clear_error(&local_error);
        if (error && !*error)
            g_set_error(error, g_quark_from_static_string("sriov"), 13,
                        "Cannot inspect live domain XML for VM '%s'", vm_name);
    } else {
        ok = _sriov_domain_xml_has_pci(stdout_text, domain, bus, slot,
                                       function, present_out, error);
    }

    g_free(stderr_text);
    g_free(stdout_text);
    return ok;
}

                                                                         
                                                                        
#define SRIOV_OTHER_QUERY_SEC 5
#define SRIOV_OTHER_TOTAL_SEC 10

                                                                            
                                                              
                                                                                        
                                                            
                                                                     
                           
gboolean
pcv_sriov_other_domain_uses_pci(const gchar *virsh_path, const gchar *vm_name,
                             guint domain, guint bus, guint slot, guint function,
                             gboolean *used_out, GError **error)
{
    const gchar *list_argv[] = {virsh_path, "list", "--name", NULL};
    const gint64 deadline = g_get_monotonic_time() + SRIOV_OTHER_TOTAL_SEC * G_USEC_PER_SEC;
    g_autofree gchar *names_text = NULL;
    *used_out = FALSE;
    if (!pcv_spawn_sync_timeout(list_argv, &names_text, NULL, SRIOV_OTHER_QUERY_SEC, error))
        return FALSE;
    g_auto(GStrv) names = g_strsplit(names_text ? names_text : "", "\n", -1);
    for (guint i = 0; names[i] && !*used_out; i++) {
        const gchar *name = g_strstrip(names[i]);
        if (!*name || g_strcmp0(name, vm_name) == 0)
            continue;
        gint64 left_sec = (deadline - g_get_monotonic_time()) / G_USEC_PER_SEC;
        if (left_sec < 1) {
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT,
                        "checking other VMs exceeded %d seconds", SRIOV_OTHER_TOTAL_SEC);
            return FALSE;
        }
        const gchar *argv[] = {virsh_path, "dumpxml", "--", name, NULL};
        g_autofree gchar *xml = NULL;
        if (!pcv_spawn_sync_timeout(argv, &xml, NULL, (guint)MIN(left_sec, SRIOV_OTHER_QUERY_SEC), error)) {
            g_prefix_error(error, "dumpxml of VM '%s': ", name);
            return FALSE;
        }
        if (!_sriov_domain_xml_has_pci(xml, domain, bus, slot, function, used_out, error))
            return FALSE;
    }
    return TRUE;
}
