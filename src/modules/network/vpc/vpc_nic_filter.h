   
                         
                                                                             
  
                           
                                                                                             
                                                                          
                                                                                                 
                                                                                       
                                                                      
                                                                                     
  
                                                                     
  
                                                         
                                                 
   
#pragma once

#include <glib.h>
#include <libvirt/libvirt.h>

#include "vpc_model.h"                                

G_BEGIN_DECLS

typedef enum {
    PCV_VPC_NIC_ERROR = -2,
    PCV_VPC_NIC_MISMATCH = -1,
    PCV_VPC_NIC_MISSING = 0,
    PCV_VPC_NIC_MATCH = 1,
} PcvVpcNicMatch;

                                                                                         
                                         
PcvVpcNicMatch pcv_vpc_nic_match(virDomainPtr dom, guint xml_flags, const gchar *mac_address,
                                 const gchar *bridge_name, const gchar *interface_id, GError **error);

typedef enum {
    PCV_VPC_FILTER_ERROR = -2,                                  
    PCV_VPC_FILTER_FOREIGN = -1,                                                             
    PCV_VPC_FILTER_ABSENT = 0,
    PCV_VPC_FILTER_EXPECTED = 1,
} PcvVpcFilterState;

                                                                                                  
                                                                              
PcvVpcFilterState pcv_vpc_nic_filter_state(const gchar *domain_xml, const gchar *mac_address, const gchar *ip_address,
                                           gchar **interface_xml_out, gchar **filter_out);

                                                                           
gchar *pcv_vpc_nic_filter_augment(const gchar *interface_xml, const gchar *ip_address);

                                            
gboolean pcv_vpc_nic_filter_available(virConnectPtr conn, GError **error);

                                                                                                              
                                                                     
gboolean pcv_vpc_nic_filter_ensure(virConnectPtr conn, virDomainPtr dom, const gchar *mac_address,
                                   const gchar *bridge_name, const gchar *ip_address, GError **error);

                                                         
gboolean pcv_vpc_nic_filter_live_ok(virDomainPtr dom, const gchar *mac_address, const gchar *ip_address);

                                     
typedef struct {
    const gchar *mac_address;
    const gchar *bridge_name;
    const gchar *ip_address;
} PcvVpcNicRef;

                                                                                              
                                                                                    
                                                                            
gboolean pcv_vpc_nic_filter_after_revert(virConnectPtr conn, virDomainPtr dom, const gchar *vm_name,
                                         const PcvVpcNicRef *refs, gsize count,
                                         gboolean (*bridge_managed)(const gchar *bridge_name), GError **error);

G_END_DECLS
