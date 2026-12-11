  
                                                                    
  
                           
                                                               
                                                                   
                                                                
                                                       
                                                                     
                                                                        
                                                                     
  
                       
                                                            
                               
   
#include "cli_flags.h"
#include "cli_rpc.h"
#include "cli_secret_echo.h"

#include <string.h>

typedef enum {
    PLAIN,                       
    SELF,                             
    NO_STRAY,                                    
    FREE_FROM,                                             
    FREE_AT,                               
    NAMES,                                          
    FREE_LEADING,                                             
} FlagRule;

typedef struct {
    const char *object;
    const char *action;                                     
    const char *flags;                    
    FlagRule rule;
    int index;
} FlagSpec;

#define SECURITY_PAGE "--limit= --offset= --severity= --source= --status="

  
            
                                                                    
                         
                                                                         
                                
                                                                            
                                                                              
                                                                
   
static const FlagSpec SPECS[] = {
    {"alert", "set", "--cpu_warn= --cpu_crit= --mem_warn= --mem_crit= --webhook=", PLAIN, 0},
    {"agent", "set", "", SELF, 0},
    {"audit", "search", "--user= --from= --to= --method= --limit=", PLAIN, 0},
    {"auth", "create", "--reuse-deleted-name", FREE_LEADING, 3},
    {"auth", "delete", "", FREE_AT, 2},
    {"backup", "delete", "", FREE_AT, 2},
    {"auth", "retire-name", "", SELF, 0},
    {"backup", "hostkey", "", SELF, 0},
    {"backup", "replicate", "--target= --user=", PLAIN, 0},
    {"backup", "set", "--interval= --retention=", PLAIN, 0},
    {"container", "create", "--image= --memory_mb= --vcpu_count= --network_bridge= --privileged", PLAIN, 0},
    {"container", "destroy", "", FREE_AT, 2},
    {"container", "env-delete", "", NAMES, 3},
    {"container", "env-list", "", FREE_AT, 2},
    {"container", "env-set", "", FREE_AT, 4},                          
    {"container", "health-delete", "", FREE_AT, 2},
    {"container", "health-get", "", FREE_AT, 2},
    {"container", "metrics", "", FREE_AT, 2},
    {"container", "nic-list", "", FREE_AT, 2},
    {"container", "volume-list", "", FREE_AT, 2},
    {"container", "exec", "", FREE_AT, 3},
    {"container", "health-set", "--type= --target= --interval= --timeout=", PLAIN, 0},
    {"container", "logs", "--lines=", FREE_AT, 2},
    {"container", "nic-attach", "--bridge= --mac=", PLAIN, 0},
    {"container", "nic-detach", "--nic-name=", FREE_AT, 2},
    {"container", "set-bandwidth", "--inbound= --outbound=", PLAIN, 0},
    {"container", "set-limits", "--memory_mb= --cpu_quota=", PLAIN, 0},
    {"container", "stop", "--force", FREE_AT, 2},
    {"container", "volume-attach", "--rw", PLAIN, 0},
    {"container", "volume-detach", "", NAMES, 3},
    {"container", "volume-guard-hook", "", SELF, 0},                       
    {"container", "volume-ns-detach", "", SELF, 0},                                           
    {"device", "disk", "--source= --target= --bus=", PLAIN, 0},
    {"dpdk", "bridge", "--mtu=", SELF, 0},
    {"host", "devices", "", SELF, 0},
    {"monitor", "diag", "", SELF, 0},
    {"monitor", "processes", "--type= --top=", PLAIN, 0},
    {"network", "create", "--mode= --cidr= --iface= --uplink-mode= --confirm-dedicated-uplink --confirm-shared-uplink --mtu=", PLAIN, 0},
    {"network", "delete", "", FREE_AT, 2},
    {"network", "dhcp", "--enable --disable", PLAIN, 0},
    {"network", "edit", "--mode= --cidr=", PLAIN, 0},
    {"network", "qos-set", "--rate-mbps= --burst-kb=", PLAIN, 0},
    {"node", "drain", "--timeout=", PLAIN, 0},
    {"ovn", "dhcp", "--switch=", PLAIN, 0},
    {"resource", NULL, "", SELF, 0},
    {"security", "baseline-refresh", "--path=", PLAIN, 0},
    {"security", "close", "--reason=", PLAIN, 0},
    {"security", "dismiss", "--reason=", PLAIN, 0},
    {"security", "events", SECURITY_PAGE, PLAIN, 0},
    {"security-group", "delete", "", FREE_AT, 2},
    {"security-group", "detach", "", NAMES, 3},
                                                          
    {"security-group", "rule", "--direction= --proto= --port=", NO_STRAY, 4},
    {"snapshot", "delete", "", NAMES, 3},
    {"snapshot", "list", "", FREE_AT, 2},
    {"sriov", "set", "--mac= --vlan= --spoofchk=", PLAIN, 0},
    {"storage", "zvol", "--size=", PLAIN, 0},
    {"template", "create", "--vcpu= --memory_mb= --disk_gb= --os_variant=", PLAIN, 0},
    {"template", "delete", "", FREE_AT, 2},
    {"vm", "autostart", "--enable --disable", PLAIN, 0},
    {"vm", "bandwidth", "--inbound= --inbound-kbps= --outbound= --outbound-kbps= --rate=", PLAIN, 0},
    {"vm", "blkio-set", "--read_bps= --write_bps= --read_iops= --write_iops=", PLAIN, 0},
    {"vm", "clone", "--mode= --template-prepared --guest-reset --no-guest-reset", PLAIN, 0},
    {"vm", "config-history", "", SELF, 0},
    {"vm", "config-history-show", "", SELF, 0},
    {"vm", "create", "--vcpu= --memory_mb= --disk_size_gb= --iso_path= --network_bridge= --storage_type= "
                     "--storage_pool= --image_dir= --qos_min_mbps= --qos_max_mbps= --help -h", PLAIN, 0},
    {"vm", "delete", "", FREE_AT, 2},
    {"vm", "delete-status", "", FREE_AT, 2},
    {"vm", "disk-throttle", "--device= --read-iops= --write-iops=", PLAIN, 0},
    {"vm", "export-ova", "--output-dir= --output=", PLAIN, 0},
    {"vm", "guest-exec", "", FREE_FROM, 3},
    {"vm", "import-ova", "--pool=", PLAIN, 0},
    {"vm", "inspect", "", SELF, 0},
    {"vm", "limit", "--cpu= --mem=", PLAIN, 0},
    {"vm", "owner", "", SELF, 0},
    {"vm", "pin-vcpu", "--vcpu= --cpuset=", PLAIN, 0},
    {"vm", "schedule", "--start= --stop=", PLAIN, 0},
    {"vm", "snapshot-delete-all", "--prefix= --keep=", PLAIN, 0},
    {"vm", "rename", "", FREE_AT, 2},
    {"vm", "stop", "", FREE_AT, 2},
    {"vm", "usb-attach", "", SELF, 0},
    {"vpc", NULL, "", SELF, 0},
};

  
                                             
                                                                     
                                                                                       
                                                                                    
                                                                     
                                                                   
   
                                                                      
                                      
static const struct { const char *object; const char *action; int min_argc; } SELF_HELP_GUARDED[] = {
    {"vm", "owner", 4}, {"vpc", "pool-set", 4}, {"auth", "retire-name", 3},
    {"resource", "unregister", 3}, {"resource", "grant", 4}, {"resource", "revoke", 4}, {"resource", "register", 5},
    {"vm", "usb-attach", 5},
};

static gboolean
_is_help_word(const char *token)
{
    return g_strcmp0(token, "--help") == 0 || g_strcmp0(token, "-h") == 0;
}

                                                      
static const char *
_help_in_name_slot(int argc, char **argv, FlagRule rule, int index)
{
    int last = -1;                         
    if (rule == FREE_AT && index == 2)
        last = 2;                                                              
    else if (rule == NAMES)
        last = index;
    else if (rule == SELF) {
        for (gsize i = 0; i < G_N_ELEMENTS(SELF_HELP_GUARDED); i++) {
            if (g_strcmp0(argv[0], SELF_HELP_GUARDED[i].object) == 0 && g_strcmp0(argv[1], SELF_HELP_GUARDED[i].action) == 0 &&
                argc >= SELF_HELP_GUARDED[i].min_argc)
                last = argc - 1;
        }
    }
    for (int i = 2; i <= last && i < argc; i++) {
        if (_is_help_word(argv[i]))
            return argv[i];
    }
    return NULL;
}

                                                                              
static const FlagSpec *
_find_spec(const char *object, const char *action)
{
    for (gsize i = 0; i < G_N_ELEMENTS(SPECS); i++) {
        if (g_strcmp0(SPECS[i].object, object) == 0 &&
            (!SPECS[i].action || g_strcmp0(SPECS[i].action, action) == 0))
            return &SPECS[i];
    }
    return NULL;
}

                                                         
static gboolean
_known(const char *flags, const char *token, gboolean *takes_value)
{
    gsize length = strlen(token);
    for (const char *p = flags; *p;) {
        gsize item = strcspn(p, " ");
        gboolean value = item > 0 && p[item - 1] == '=';
        if (item - (value ? 1 : 0) == length && strncmp(p, token, length) == 0) {
            *takes_value = value;
            return TRUE;
        }
        p += item;
        while (*p == ' ') p++;
    }
    return FALSE;
}

                                                                              
static gboolean
_looks_like_option(const char *token)
{
    return token[0] == '-' && token[1] != '\0' && !g_ascii_isdigit(token[1]);
}

                                                        
static gboolean
_reject(int argc, char **argv, const char *what, const char *token)
{
    gboolean hide = pcv_cli_argv_has_secret(argc, argv);
    g_autofree gchar *name = g_strndup(token, strcspn(token, "="));
    g_printerr("%s[!] %s %s: %s %s; nothing was sent. Global options (--format=, --socket=) go before the command.%s\n",
               ce(CYBER_RED), argv[0], argv[1], what, hide ? "(hidden)" : name, ce(CYBER_RESET));
    return FALSE;
}

gboolean
cli_flags_check(int argc, char **argv)
{
      
                              
                                    
                                                            
                                                              
                                            
       
    if (argc < 2) return TRUE;
    const FlagSpec *spec = _find_spec(argv[0], argv[1]);
    const char *flags = spec ? spec->flags : "";
    FlagRule rule = spec ? spec->rule : PLAIN;
    int index = spec ? spec->index : 0;
    const char *help_word = _help_in_name_slot(argc, argv, rule, index);
    if (help_word) {
        g_printerr("%s[!] %s %s: %s is a help request, not a name; nothing was sent. Usage: pcvctl %s --help%s\n",
                   ce(CYBER_RED), argv[0], argv[1], help_word, argv[0], ce(CYBER_RESET));
        return FALSE;
    }
    if (rule == SELF) return TRUE;

    int leading = 0;
    for (int i = 2; i < argc; i++) {
        if (rule == FREE_FROM && i >= index) break;
        if (rule == FREE_AT && i == index) continue;
        if (rule == NAMES && i <= index) continue;
        gboolean takes_value = FALSE;
        gboolean known = _known(flags, argv[i], &takes_value);
        if (!known && rule == FREE_LEADING && leading < index) {
            leading++;
            continue;
        }
        if (!known) {
            if (_looks_like_option(argv[i]))
                return _reject(argc, argv, "unknown option", argv[i]);
            if (rule == NO_STRAY && i >= index)
                return _reject(argc, argv, "unexpected argument", argv[i]);
            continue;
        }
        if (takes_value) {
            if (i + 1 >= argc)
                return _reject(argc, argv, "option needs a value", argv[i]);
            i++;
        }
    }
    return TRUE;
}
