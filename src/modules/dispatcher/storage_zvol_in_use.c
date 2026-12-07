                           
                                                                                             
                                                                                                     
                                                                                       
                                                             
  
                       
                                                                
#include "storage_zvol_in_use.h"
#include "vm_delete_plan.h"
#include "../virt/virt_conn_pool.h"
#include <gio/gio.h>
#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

                                  
static gboolean
_digits_after(const gchar *tail, const gchar *sep)
{
    if (!g_str_has_prefix(tail, sep))
        return FALSE;
    const gchar *p = tail + strlen(sep);
    if (!*p)
        return FALSE;
    while (g_ascii_isdigit(*p))
        p++;
    return *p == '\0';
}

gboolean
pcv_zvol_ref_matches(const gchar *ref, const gchar *dataset, const gchar *dev_root)
{
    if (!ref || !dataset || !*dataset)
        return FALSE;
    g_autofree gchar *link = g_strdup_printf("%s/zvol/%s", dev_root, dataset);
    if (g_str_has_prefix(ref, link)) {
        const gchar *tail = ref + strlen(link);
        if (!*tail || *tail == '@' || _digits_after(tail, "-part"))
            return TRUE;
    }
    char want[PATH_MAX], got[PATH_MAX];
    if (ref[0] != '/' || !realpath(link, want) || !realpath(ref, got) || !g_str_has_prefix(got, want))
        return FALSE;
    const gchar *tail = got + strlen(want);
    return !*tail || _digits_after(tail, "p");
}

                                                                       
static gboolean
_domain_refers(virDomainPtr dom, unsigned int flags, const gchar *dataset, gboolean *refers, GError **error)
{
    const char *name = virDomainGetName(dom);
    char *xml = virDomainGetXMLDesc(dom, flags);
    if (!xml) {
        if (virGetLastErrorCode() == VIR_ERR_NO_DOMAIN)
            return TRUE;
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot read the definition of VM '%s'", name ? name : "?");
        return FALSE;
    }
    g_autoptr(GPtrArray) refs = pcv_vm_delete_xml_disk_refs(xml, error);
    free(xml);
    if (!refs)
        return FALSE;
    for (guint i = 0; i < refs->len && !*refers; i++) {
        const PcvVmDeleteDiskRef *ref = g_ptr_array_index(refs, i);
        *refers = pcv_zvol_ref_matches(ref->path, dataset, "/dev");
    }
    return TRUE;
}

gboolean
pcv_zvol_find_vm_user(const gchar *dataset, gchar **vm_out, GError **error)
{
    *vm_out = NULL;
    virConnectPtr conn = virt_conn_pool_acquire();
    if (!conn) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "libvirt connection is not available");
        return FALSE;
    }
    virDomainPtr *domains = NULL;
    int count = virConnectListAllDomains(conn, &domains, 0);
    if (count < 0) {
        virt_conn_pool_release(conn);
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot list VMs");
        return FALSE;
    }
    gboolean ok = TRUE;
    for (int i = 0; i < count; i++) {
        if (ok && !*vm_out) {
            gboolean refers = FALSE;
            int active = virDomainIsActive(domains[i]);
            if (active < 0 && virGetLastErrorCode() != VIR_ERR_NO_DOMAIN) {
                g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot determine whether a VM is running");
                ok = FALSE;
            } else if (virDomainIsPersistent(domains[i]) != 0) {
                ok = _domain_refers(domains[i], VIR_DOMAIN_XML_INACTIVE, dataset, &refers, error);
            }
            if (ok && !refers && active == 1)
                ok = _domain_refers(domains[i], 0, dataset, &refers, error);
            if (ok && refers) {
                const char *name = virDomainGetName(domains[i]);
                *vm_out = g_strdup(name ? name : "?");
            }
        }
        virDomainFree(domains[i]);
    }
    free(domains);
    virt_conn_pool_release(conn);
    return ok;
}
