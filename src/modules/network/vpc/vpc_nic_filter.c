   
                         
                                        
  
                           
                                                                                          
                                                                                  
  
                                                              
   
#include "vpc_nic_filter.h"

#include "vpc_model.h"

#include <arpa/inet.h>
#include <libvirt/virterror.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <stdlib.h>
#include <string.h>

PcvVpcNicMatch
pcv_vpc_nic_match(virDomainPtr dom,
                  guint xml_flags,
                  const gchar *mac_address,
                  const gchar *bridge_name,
                  const gchar *interface_id,
                  GError **error)
{
    char *xml = virDomainGetXMLDesc(dom, xml_flags);
    if (!xml) {
        virErrorPtr e = virGetLastError();
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_IO,
                    "VM NIC XML 조회 실패: %s", e ? e->message : "unknown");
        return PCV_VPC_NIC_ERROR;
    }
    xmlDocPtr doc = xmlReadMemory(xml, (gint)strlen(xml), "vpc-domain.xml", NULL,
                                  XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
    free(xml);
    if (!doc) {
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_IO, "VM NIC XML 파싱 실패");
        return PCV_VPC_NIC_ERROR;
    }
    PcvVpcNicMatch result = PCV_VPC_NIC_MISSING;
    GQueue queue = G_QUEUE_INIT;
    g_queue_push_tail(&queue, xmlDocGetRootElement(doc));
    while (!g_queue_is_empty(&queue) && result == PCV_VPC_NIC_MISSING) {
        xmlNodePtr node = g_queue_pop_head(&queue);
        for (xmlNodePtr cur = node; cur; cur = cur->next) {
            if (cur->type == XML_ELEMENT_NODE &&
                xmlStrcmp(cur->name, BAD_CAST "interface") == 0) {
                xmlChar *mac = NULL; xmlChar *bridge = NULL; xmlChar *actual_interface_id = NULL;
                for (xmlNodePtr child = cur->children; child; child = child->next) {
                    if (child->type != XML_ELEMENT_NODE) continue;
                    if (xmlStrcmp(child->name, BAD_CAST "mac") == 0)
                        mac = xmlGetProp(child, BAD_CAST "address");
                    else if (xmlStrcmp(child->name, BAD_CAST "source") == 0)
                        bridge = xmlGetProp(child, BAD_CAST "bridge");
                    else if (xmlStrcmp(child->name, BAD_CAST "virtualport") == 0)
                        for (xmlNodePtr parameter = child->children; parameter;
                             parameter = parameter->next)
                            if (parameter->type == XML_ELEMENT_NODE &&
                                xmlStrcmp(parameter->name, BAD_CAST "parameters") == 0) {
                                actual_interface_id = xmlGetProp(
                                    parameter, BAD_CAST "interfaceid");
                                break;
                            }
                }
                if (mac && g_ascii_strcasecmp((const gchar *)mac, mac_address) == 0) {
                    gboolean bridge_match = bridge &&
                        g_strcmp0((const gchar *)bridge, bridge_name) == 0;
                    gboolean interface_match = !interface_id ||
                        (actual_interface_id && g_strcmp0(
                            (const gchar *)actual_interface_id, interface_id) == 0);
                    result = bridge_match && interface_match
                        ? PCV_VPC_NIC_MATCH : PCV_VPC_NIC_MISMATCH;
                }
                if (mac) xmlFree(mac);
                if (bridge) xmlFree(bridge);
                if (actual_interface_id) xmlFree(actual_interface_id);
                if (result != PCV_VPC_NIC_MISSING) break;
            }
            if (cur->children) g_queue_push_tail(&queue, cur->children);
        }
    }
    xmlFreeDoc(doc);
    return result;
}

                                                                           
                                                                             
                                                                                
                                                                       
  
                                                                    
                                                 

                                                                                         
static xmlDocPtr
_parse_xml(const gchar *xml)
{
    return xml ? xmlReadMemory(xml, (gint)strlen(xml), "vpc-nic.xml", NULL,
                               XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING) : NULL;
}

static gboolean
_is_element(xmlNodePtr node, const gchar *name)
{
    return node->type == XML_ELEMENT_NODE && xmlStrcmp(node->name, BAD_CAST name) == 0;
}

                                                                                
static xmlNodePtr
_find_interface(xmlDocPtr doc, const gchar *mac_address)
{
    GQueue queue = G_QUEUE_INIT;
    g_queue_push_tail(&queue, xmlDocGetRootElement(doc));
    xmlNodePtr found = NULL;
    while (!g_queue_is_empty(&queue) && !found) {
        for (xmlNodePtr cur = g_queue_pop_head(&queue); cur && !found; cur = cur->next) {
            for (xmlNodePtr child = _is_element(cur, "interface") ? cur->children : NULL;
                 child && !found; child = child->next) {
                if (!_is_element(child, "mac")) continue;
                xmlChar *mac = xmlGetProp(child, BAD_CAST "address");
                if (mac && g_ascii_strcasecmp((const gchar *)mac, mac_address) == 0)
                    found = cur;
                if (mac) xmlFree(mac);
            }
            if (cur->children) g_queue_push_tail(&queue, cur->children);
        }
    }
    g_queue_clear(&queue);
    return found;
}

                                                        
static gboolean
_prop_equals(xmlNodePtr node, const gchar *name, const gchar *want)
{
    xmlChar *value = xmlGetProp(node, BAD_CAST name);
    gboolean ok = value && g_strcmp0((const gchar *)value, want) == 0;
    if (value) xmlFree(value);
    return ok;
}

                                                              
static gchar *
_dump_node(xmlDocPtr doc, xmlNodePtr node)
{
    xmlBufferPtr buffer = xmlBufferCreate();
    gchar *out = buffer && xmlNodeDump(buffer, doc, node, 0, 0) >= 0
        ? g_strdup((const gchar *)xmlBufferContent(buffer)) : NULL;
    if (buffer) xmlBufferFree(buffer);
    return out;
}

PcvVpcFilterState
pcv_vpc_nic_filter_state(const gchar *domain_xml, const gchar *mac_address, const gchar *ip_address,
                         gchar **interface_xml_out, gchar **filter_out)
{
    if (interface_xml_out) *interface_xml_out = NULL;
    if (filter_out) *filter_out = NULL;
    xmlDocPtr doc = _parse_xml(domain_xml);
    xmlNodePtr nic = doc ? _find_interface(doc, mac_address) : NULL;
    if (!nic) {
        if (doc) xmlFreeDoc(doc);
        return PCV_VPC_FILTER_ERROR;
    }
                                                                         
    xmlNodePtr reference = NULL;
    guint references = 0;
    for (xmlNodePtr child = nic->children; child; child = child->next)
        if (_is_element(child, "filterref")) {
            if (!reference) reference = child;
            references++;
        }
                                                                                   
                                 
    PcvVpcFilterState state = PCV_VPC_FILTER_ABSENT;
    if (reference) {
        guint parameters = 0;
        gboolean all_expected = TRUE;
        for (xmlNodePtr child = reference->children; child; child = child->next) {
            if (child->type != XML_ELEMENT_NODE) continue;
            parameters++;
            all_expected = all_expected && _is_element(child, "parameter") &&
                _prop_equals(child, "name", "IP") && _prop_equals(child, "value", ip_address);
        }
        state = references == 1 && parameters == 1 && all_expected &&
                _prop_equals(reference, "filter", PCV_VPC_NIC_FILTER_NAME)
            ? PCV_VPC_FILTER_EXPECTED : PCV_VPC_FILTER_FOREIGN;
        if (filter_out) {
            xmlChar *name = xmlGetProp(reference, BAD_CAST "filter");
            *filter_out = name ? g_strdup((const gchar *)name) : NULL;
            if (name) xmlFree(name);
        }
    }
    if (interface_xml_out)
        *interface_xml_out = _dump_node(doc, nic);
    xmlFreeDoc(doc);
    return state;
}

gchar *
pcv_vpc_nic_filter_augment(const gchar *interface_xml, const gchar *ip_address)
{
                                                                                    
    struct in_addr parsed;
    if (!ip_address || inet_pton(AF_INET, ip_address, &parsed) != 1)
        return NULL;
    xmlDocPtr doc = _parse_xml(interface_xml);
    xmlNodePtr root = doc ? xmlDocGetRootElement(doc) : NULL;
    gboolean usable = root && _is_element(root, "interface");
    for (xmlNodePtr child = usable ? root->children : NULL; child; child = child->next)
        usable = usable && !_is_element(child, "filterref");
    gchar *out = NULL;
    if (usable) {
        xmlNodePtr reference = xmlNewChild(root, NULL, BAD_CAST "filterref", NULL);
        xmlNewProp(reference, BAD_CAST "filter", BAD_CAST PCV_VPC_NIC_FILTER_NAME);
        xmlNodePtr parameter = xmlNewChild(reference, NULL, BAD_CAST "parameter", NULL);
        xmlNewProp(parameter, BAD_CAST "name", BAD_CAST "IP");
        xmlNewProp(parameter, BAD_CAST "value", BAD_CAST ip_address);
        out = _dump_node(doc, root);
    }
    if (doc) xmlFreeDoc(doc);
    return out;
}

                                                               
static const gchar *
_libvirt_message(void)
{
    virErrorPtr e = virGetLastError();
    return e && e->message ? e->message : "unknown";
}

                                                                    
                                                                                
gboolean
pcv_vpc_nic_filter_available(virConnectPtr conn, GError **error)
{
    virNWFilterPtr filter = virNWFilterLookupByName(conn, PCV_VPC_NIC_FILTER_NAME);
    if (!filter) {
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_IO,
                    "libvirt nwfilter '" PCV_VPC_NIC_FILTER_NAME "' 를 확인할 수 없습니다: %s", _libvirt_message());
        virResetLastError();
        return FALSE;
    }
    virNWFilterFree(filter);
    return TRUE;
}

                                         
static PcvVpcFilterState
_domain_filter_state(virDomainPtr dom, guint flags, const gchar *mac_address, const gchar *ip_address,
                     gchar **interface_xml_out, gchar **filter_out)
{
    if (interface_xml_out) *interface_xml_out = NULL;
    if (filter_out) *filter_out = NULL;
    char *xml = virDomainGetXMLDesc(dom, flags);
    if (!xml)
        return PCV_VPC_FILTER_ERROR;
    PcvVpcFilterState state = pcv_vpc_nic_filter_state(xml, mac_address, ip_address, interface_xml_out, filter_out);
    free(xml);
    return state;
}

                                                                                 
                                                                                      
                                                        
gboolean
pcv_vpc_nic_filter_ensure(virConnectPtr conn, virDomainPtr dom, const gchar *mac_address,
                          const gchar *bridge_name, const gchar *ip_address, GError **error)
{
                                                          
    if (!pcv_vpc_nic_filter_available(conn, error))
        return FALSE;
    PcvVpcNicMatch match = pcv_vpc_nic_match(dom, VIR_DOMAIN_XML_INACTIVE, mac_address, bridge_name, NULL, error);
    if (match != PCV_VPC_NIC_MATCH) {
        if (match != PCV_VPC_NIC_ERROR)
            g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_CONFLICT,
                        "필터를 걸 VPC NIC 가 persistent 정의에 attachment 의 MAC·bridge 로 없습니다");
        return FALSE;
    }
    g_autofree gchar *nic = NULL;
    g_autofree gchar *found = NULL;
    PcvVpcFilterState state = _domain_filter_state(dom, VIR_DOMAIN_XML_INACTIVE, mac_address, ip_address, &nic, &found);
    if (state == PCV_VPC_FILTER_EXPECTED)
        return TRUE;
    if (state == PCV_VPC_FILTER_FOREIGN) {
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_CONFLICT,
                    "VPC NIC 에 기대와 다른 필터 선언이 있어 덮어쓰지 않습니다(filter=%s)", found ? found : "(없음)");
        return FALSE;
    }
    g_autofree gchar *updated = state == PCV_VPC_FILTER_ABSENT && nic
        ? pcv_vpc_nic_filter_augment(nic, ip_address) : NULL;
    if (!updated) {
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_IO, "VPC NIC 의 필터 상태를 확인하지 못했습니다");
        return FALSE;
    }
                                                                                       
                                                         
    if (virDomainUpdateDeviceFlags(dom, updated, VIR_DOMAIN_AFFECT_CONFIG) < 0) {
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_IO, "VPC NIC 필터 선언 갱신 실패: %s", _libvirt_message());
        return FALSE;
    }
    if (_domain_filter_state(dom, VIR_DOMAIN_XML_INACTIVE, mac_address, ip_address, NULL, NULL)
            != PCV_VPC_FILTER_EXPECTED) {
        g_set_error(error, PCV_VPC_ERROR, PCV_VPC_ERROR_IO,
                    "VPC NIC 필터 선언을 갱신 뒤의 정의에서 확인하지 못했습니다");
        return FALSE;
    }
    return TRUE;
}

                                                                                  
gboolean
pcv_vpc_nic_filter_live_ok(virDomainPtr dom, const gchar *mac_address, const gchar *ip_address)
{
    return _domain_filter_state(dom, 0, mac_address, ip_address, NULL, NULL) == PCV_VPC_FILTER_EXPECTED;
}

                                                                                            
static void
_warn_unrecorded(virDomainPtr dom, const gchar *vm_name, const PcvVpcNicRef *refs, gsize count,
                 gboolean (*bridge_managed)(const gchar *bridge_name))
{
    char *xml = virDomainGetXMLDesc(dom, VIR_DOMAIN_XML_INACTIVE);
    xmlDocPtr doc = _parse_xml(xml);
    if (xml) free(xml);
    if (!doc) {
        g_warning("[vpc-nic] VM '%s': 되돌린 정의를 읽지 못해 기록 없는 NIC 를 확인하지 못했습니다", vm_name);
        return;
    }
    GQueue queue = G_QUEUE_INIT;
    g_queue_push_tail(&queue, xmlDocGetRootElement(doc));
    while (!g_queue_is_empty(&queue)) {
        for (xmlNodePtr cur = g_queue_pop_head(&queue); cur; cur = cur->next) {
            if (cur->children) g_queue_push_tail(&queue, cur->children);
            if (!_is_element(cur, "interface")) continue;
            xmlChar *mac = NULL, *bridge = NULL;
            for (xmlNodePtr child = cur->children; child; child = child->next) {
                if (_is_element(child, "mac")) mac = xmlGetProp(child, BAD_CAST "address");
                else if (_is_element(child, "source")) bridge = xmlGetProp(child, BAD_CAST "bridge");
            }
            if (bridge && bridge_managed((const gchar *)bridge)) {
                gboolean recorded = FALSE;
                for (gsize i = 0; mac && i < count && !recorded; i++)
                    recorded = g_ascii_strcasecmp((const gchar *)mac, refs[i].mac_address) == 0 &&
                               g_strcmp0((const gchar *)bridge, refs[i].bridge_name) == 0;
                if (!recorded)
                    g_warning("[vpc-nic] VM '%s': attachment 기록에 없는 NIC 가 VPC 관리 bridge 를 가리킵니다(mac=%s bridge=%s) — 가이드에 따라 그 NIC 를 제거하세요",
                              vm_name, mac ? (const gchar *)mac : "?", (const gchar *)bridge);
            }
            if (mac) xmlFree(mac);
            if (bridge) xmlFree(bridge);
        }
    }
    xmlFreeDoc(doc);
}

gboolean
pcv_vpc_nic_filter_after_revert(virConnectPtr conn, virDomainPtr dom, const gchar *vm_name,
                                const PcvVpcNicRef *refs, gsize count,
                                gboolean (*bridge_managed)(const gchar *bridge_name), GError **error)
{
                                                                  
    gboolean ok = TRUE;
    gboolean running = virDomainIsActive(dom) == 1;
    for (gsize i = 0; i < count; i++) {
        g_autoptr(GError) nic_error = NULL;
        PcvVpcNicMatch match = pcv_vpc_nic_match(dom, VIR_DOMAIN_XML_INACTIVE, refs[i].mac_address,
                                                 refs[i].bridge_name, NULL, &nic_error);
        if (match == PCV_VPC_NIC_MISSING)
            g_warning("[vpc-nic] VM '%s': 되돌린 정의에 attachment NIC(mac=%s)가 없습니다 — vpc.reconcile 이 다시 붙입니다",
                      vm_name, refs[i].mac_address);
        else if (match == PCV_VPC_NIC_MATCH)
            pcv_vpc_nic_filter_ensure(conn, dom, refs[i].mac_address, refs[i].bridge_name, refs[i].ip_address, &nic_error);
                                                                           
        if (nic_error) {
            g_warning("[vpc-nic] VM '%s': %s", vm_name, nic_error->message);
            if (ok)
                g_propagate_error(error, g_steal_pointer(&nic_error));
            ok = FALSE;
        }
        if (running && pcv_vpc_nic_match(dom, 0, refs[i].mac_address, refs[i].bridge_name, NULL, NULL) == PCV_VPC_NIC_MATCH &&
            !pcv_vpc_nic_filter_live_ok(dom, refs[i].mac_address, refs[i].ip_address))
            g_warning("[vpc-nic] VM '%s': 실행 중인 정의에는 VPC NIC 필터가 없습니다 — VM 을 완전히 종료하고 다시 시작해야 적용됩니다",
                      vm_name);
    }
    _warn_unrecorded(dom, vm_name, refs, count, bridge_managed);
    return ok;
}
