   
                               
                                                                             
  
                           
                                                                                   
                                                                        
  
                                       
   
#include "security_group.h"

static gint g_sg_state_unknown = 0;

gboolean
pcv_security_group_state_unknown(void)
{
    return g_atomic_int_get(&g_sg_state_unknown) != 0;
}

void
pcv_security_group_state_set_unknown(gboolean unknown)
{
    g_atomic_int_set(&g_sg_state_unknown, unknown ? 1 : 0);
}
