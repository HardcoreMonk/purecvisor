#!/bin/bash
                                                                           
                                                                     
                                                                                  
                                                                  
                                                            
                                          
                                           
      
 
                                                         
                                                                          
                                                                          
                                                       
 
                
                                                                              
                                             
                           
 
                                                          

set -uo pipefail

                                                                        
GREEN='\033[0;32m'; RED='\033[0;31m'
YELLOW='\033[1;33m'; CYAN='\033[0;36m'; NC='\033[0m'

                                                                        
SOCKET_PATH="/var/run/purecvisor/daemon.sock"
PASS=0; FAIL=0; SKIP=0; TOTAL=0

                                                                        
log()  { echo -e "${CYAN}[INFO]${NC} $*"; }
pass() { echo -e "${GREEN}[PASS]${NC} $*"; PASS=$((PASS+1)); TOTAL=$((TOTAL+1)); }
fail() { echo -e "${RED}[FAIL]${NC} $*"; FAIL=$((FAIL+1)); TOTAL=$((TOTAL+1)); }
skip() { echo -e "${YELLOW}[SKIP]${NC} $*"; SKIP=$((SKIP+1)); TOTAL=$((TOTAL+1)); }

rpc() { echo "$1" | nc -U "$SOCKET_PATH" 2>/dev/null || true; }

rpc_check() {
    local name="$1" resp="$2"
    if [ -z "$resp" ]; then
        fail "$name (empty response)"; return
    fi
    if echo "$resp" | grep -q '"result"'; then
        pass "$name"; return
    fi
    if echo "$resp" | grep -q '"error"'; then
        if echo "$resp" | grep -q '32601'; then
            skip "$name (method not registered)"
        else
            pass "$name (valid error response)"
        fi
    else
        fail "$name (not valid JSON-RPC)"; echo "  Response: $resp"
    fi
}

assert_contains() {
    local name="$1" resp="$2" pat="$3"
    if echo "$resp" | grep -q "$pat"; then pass "$name"
    else fail "$name (expected '$pat')"; echo "  Response: $resp"; fi
}

assert_valid_jsonrpc() {
    local name="$1" resp="$2"
    if [ -z "$resp" ]; then fail "$name (empty response)"; return; fi
    if echo "$resp" | grep -q '"jsonrpc"'; then pass "$name"
    else fail "$name (not valid JSON-RPC)"; echo "  Response: $resp"; fi
}

                                                                        
log "=========================================="
log " VM Hotplug / Lifecycle Control — SAFE"
log "=========================================="
echo ""

if [ ! -S "$SOCKET_PATH" ]; then
    echo -e "${RED}[ERROR]${NC} Daemon socket not found: $SOCKET_PATH"
    echo "  SKIP: All tests skipped (daemon not running)"; exit 0
fi

PROBE=$(rpc '{"jsonrpc":"2.0","method":"vm.list","params":{},"id":"probe"}')
if [ -z "$PROBE" ]; then
    echo -e "${RED}[ERROR]${NC} Daemon unresponsive"
    echo "  SKIP: All tests skipped"; exit 0
fi

log "Daemon socket verified: $SOCKET_PATH"

                                                                      
TEST_VM=""
if echo "$PROBE" | grep -q '"name"'; then
    TEST_VM=$(echo "$PROBE" | grep -o '"name":"[^"]*"' | head -1 | sed 's/"name":"//;s/"//')
fi
TEST_VM="${TEST_VM:-test1}"
log "Test target VM: $TEST_VM"
echo ""

                                                                        
              
                                                                        
log "--- [1/5] vm.pause ---"

RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.pause\",\"params\":{\"name\":\"$TEST_VM\"},\"id\":\"p1\"}")
assert_valid_jsonrpc "vm.pause: valid JSON-RPC response" "$RESP"

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.pause","params":{},"id":"p2"}')
assert_contains "vm.pause: missing name returns error" "$RESP" '"error"'

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.pause","params":{"name":"__nonexistent_vm_9999__"},"id":"p3"}')
assert_contains "vm.pause: nonexistent VM returns error" "$RESP" '"error"'

echo ""

                                                                        
               
                                                                        
log "--- [2/5] vm.resume ---"

RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.resume\",\"params\":{\"name\":\"$TEST_VM\"},\"id\":\"r1\"}")
assert_valid_jsonrpc "vm.resume: valid JSON-RPC response" "$RESP"

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.resume","params":{},"id":"r2"}')
assert_contains "vm.resume: missing name returns error" "$RESP" '"error"'

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.resume","params":{"name":"__nonexistent_vm_9999__"},"id":"r3"}')
assert_contains "vm.resume: nonexistent VM returns error" "$RESP" '"error"'

echo ""

                                                                        
                
                                                                        
log "--- [3/5] vm.metrics ---"

RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.metrics\",\"params\":{\"name\":\"$TEST_VM\"},\"id\":\"m1\"}")
assert_valid_jsonrpc "vm.metrics: valid JSON-RPC response" "$RESP"

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.metrics","params":{},"id":"m2"}')
assert_valid_jsonrpc "vm.metrics: missing name returns valid JSON-RPC" "$RESP"

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.metrics","params":{"name":"__nonexistent_vm_9999__"},"id":"m3"}')
assert_valid_jsonrpc "vm.metrics: nonexistent VM returns valid JSON-RPC" "$RESP"

echo ""

                                                                        
                             
                                                                        
log "--- [4/5] vm.limit ---"

RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.limit\",\"params\":{\"name\":\"$TEST_VM\",\"cpu\":50},\"id\":\"l1\"}")
assert_valid_jsonrpc "vm.limit: valid JSON-RPC response" "$RESP"

if [ "${PCV_HOTPLUG_EXPECT_EFFECT:-0}" = "1" ]; then
    QUOTA=$(virsh -c qemu:///system schedinfo "$TEST_VM" 2>/dev/null | awk '$1 == "vcpu_quota" {print $3}')
    if echo "$RESP" | grep -q '"result"' && [ "$QUOTA" = "50000" ]; then
        pass "vm.limit: cpu 50 reaches the scheduler (vcpu_quota 50000)"
    else
        fail "vm.limit: cpu 50 reaches the scheduler (vcpu_quota='$QUOTA')"; echo "  Response: $RESP"
    fi
    RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.limit\",\"params\":{\"name\":\"$TEST_VM\",\"cpu\":-1},\"id\":\"l1r\"}")
    QUOTA=$(virsh -c qemu:///system schedinfo "$TEST_VM" 2>/dev/null | awk '$1 == "vcpu_quota" {print $3}')
    if echo "$RESP" | grep -q '"result"' && [ "$QUOTA" != "50000" ]; then
        pass "vm.limit: cpu -1 lifts the cap (vcpu_quota $QUOTA)"
    else
        fail "vm.limit: cpu -1 lifts the cap (vcpu_quota='$QUOTA')"; echo "  Response: $RESP"
    fi
fi

RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.limit\",\"params\":{\"name\":\"$TEST_VM\",\"mem\":512},\"id\":\"l1m\"}")
assert_valid_jsonrpc "vm.limit: mem returns valid JSON-RPC" "$RESP"
RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.limit\",\"params\":{\"name\":\"$TEST_VM\",\"mem\":-1},\"id\":\"l1n\"}")
assert_valid_jsonrpc "vm.limit: mem -1 returns valid JSON-RPC" "$RESP"

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.limit","params":{},"id":"l2"}')
assert_contains "vm.limit: missing name returns error" "$RESP" '"error"'

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.limit","params":{"name":"__nonexistent_vm_9999__","cpu":50},"id":"l3"}')
assert_contains "vm.limit: nonexistent VM returns error" "$RESP" '"error"'

                                                                                
for BAD in 0 -2; do
    RESP=$(rpc "{\"jsonrpc\":\"2.0\",\"method\":\"vm.limit\",\"params\":{\"name\":\"$TEST_VM\",\"cpu\":$BAD},\"id\":\"l4\"}")
    assert_contains "vm.limit: cpu $BAD is rejected (-32602)" "$RESP" '32602'
done

echo ""

                                                                        
                              
                                                                        
log "--- [5/5] Edge Cases ---"

               
RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.pause","params":{"name":""},"id":"e1"}')
assert_contains "vm.pause: empty name returns error" "$RESP" '"error"'

                       

                
RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.metrics","params":{"name":"test; DROP TABLE vms;--"},"id":"e2"}')
if echo "$RESP" | grep -q '"error"' || echo "$RESP" | grep -q '"cpu":0,"mem":0,'; then
    pass "vm.metrics: SQL injection in name returns error or an all-zero result"
else
    fail "vm.metrics: SQL injection in name returns error or an all-zero result"; echo "  Response: $RESP"
fi

RESP=$(rpc '{"jsonrpc":"2.0","method":"vm.limit","params":{"name":"../../etc/passwd","cpu":10},"id":"e3"}')
assert_contains "vm.limit: path traversal in name returns error" "$RESP" '"error"'

echo ""

                                                                        
         
                                                                        
echo "=========================================="
echo -e " Results: ${GREEN}PASS=${PASS}${NC}  ${RED}FAIL=${FAIL}${NC}  ${YELLOW}SKIP=${SKIP}${NC}  TOTAL=${TOTAL}"
echo "=========================================="

[ "$FAIL" -gt 0 ] && exit 1
exit 0
