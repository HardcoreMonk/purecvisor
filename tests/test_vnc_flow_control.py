#!/usr/bin/env python3
                                                                 
                                                  
                                                
                                     
import os
import resource
from pathlib import Path
import shlex
import re
import sys
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]

class FlowTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(prefix='pcv-vnc-flow-')
        cls.addClassCleanup(cls.temp.cleanup)
        cls.binary=Path(cls.temp.name)/'flow'
        flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','libsoup-3.0','gio-2.0','json-glib-1.0','libvirt','libxml-2.0'],text=True))
        source=os.environ.get('PCV_VNC_SOURCE','src/api/ws_server.c')
        cmd=['gcc-14','-std=gnu23','-D_GNU_SOURCE','-DPCV_CLUSTER_ENABLED=0','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-Wno-misleading-indentation','-g','-O1','-ffunction-sections','-fdata-sections','-I.','-Isrc','-Isrc/api','-Iinclude','-Iinclude/purecvisor',f'-DPCV_VNC_SOURCE="{source}"','tests/fixtures/vnc_flow_control.c','-Wl,--gc-sections','-o',str(cls.binary),*flags,*shlex.split(os.environ.get('PCV_VNC_FLAGS',''))]
        cmd[cmd.index('-Wl,--gc-sections'):cmd.index('-Wl,--gc-sections')] = ['src/modules/dispatcher/rpc_utils.c', 'src/api/drain.c', 'src/modules/dispatcher/rpc_completion.c', 'src/api/rest_shutdown.c', 'src/utils/pcv_worker_pool.c', 'src/modules/virt/vm_owner.c', 'src/modules/resource/vm_read_filter.c', 'src/modules/resource/vm_read_scope.c']
        r=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,timeout=90)
        if r.returncode:raise RuntimeError(r.stdout+r.stderr)
    def run_mode(self,mode):
        r=subprocess.run([*shlex.split(os.environ.get('PCV_VNC_PREFIX','')),str(self.binary),mode],cwd=ROOT,capture_output=True,text=True,timeout=30,preexec_fn=_no_core_dump)
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('PASS '+mode,r.stdout)
        print(r.stdout.strip(),flush=True)
        if os.environ.get('PCV_VNC_PREFIX'):print(r.stderr,flush=True)
    def test_no_tcp_before_authentication(self):self.run_mode('unauthenticated')
    def test_invalid_authentication_no_tcp(self):self.run_mode('auth-rejected')
    def test_viewer_no_tcp(self):self.run_mode('viewer-rejected')
    def test_admin_binary_bytes(self):self.run_mode('binary')
    def test_operator_owned_domain(self):self.run_mode('operator')
    def test_read_paused_until_current_ack(self):self.run_mode('checkpoint-pause')
    def test_wrong_ack_does_not_restore_credit(self):self.run_mode('wrong-ack')
    def test_ack_deadline_closes_stalled_peer(self):self.run_mode('ack-timeout')
    def test_frame_limit_closes_without_tcp_delivery(self):self.run_mode('oversized-frame')
    def test_xml_owner_namespace_and_listen(self):self.run_mode('owner-projection')
    def test_session_limit_covers_closing_objects(self):self.run_mode('session-cap')

    def test_preauth_limit_per_client(self):self.run_mode('preauth-limit')
    def test_preauth_limit_leaves_other_clients_alone(self):self.run_mode('preauth-other-client')
    def test_preauth_share_returns_on_authorization(self):self.run_mode('preauth-release-on-auth')
    def test_preauth_share_held_until_connection_is_finalized(self):self.run_mode('preauth-release-on-finalize')
    def test_preauth_share_returns_on_every_unauthenticated_exit(self):self.run_mode('preauth-release-on-exit')
    def test_preauth_share_is_not_returned_twice(self):self.run_mode('preauth-no-double-release')
    def test_global_refusal_returns_the_preauth_share(self):self.run_mode('preauth-global-refusal-returns')
    def test_async_auth_cannot_reopen_closed_proxy(self):self.run_mode('close-during-auth')
    def test_rest_shutdown_closes_active_transport(self):self.run_mode('shutdown-active')
    def test_shutdown_not_starved_by_default_ready_source(self):self.run_mode('shutdown-busy')
    def test_rest_shutdown_drains_pending_auth(self):self.run_mode('shutdown-auth')
                                                                                            
    def test_delete_closes_subject_vnc_on_owner(self):self.run_mode('subject-close')
    def test_auth_done_rechecks_subject(self):self.run_mode('subject-auth-race')
    def test_delete_closes_subject_events_ws(self):self.run_mode('events-subject')

    def test_role_lowered_closes_console_and_keeps_events(self):self.run_mode('role-lowered')
    def test_admin_lowered_to_operator_closes_admin_console(self):self.run_mode('role-lowered-admin')
    def test_same_or_higher_role_keeps_console(self):self.run_mode('role-same-or-higher')
    def test_revoked_token_closes_only_its_console(self):self.run_mode('token-revoked')
    def test_revoked_user_sessions_close_that_users_console(self):self.run_mode('user-sessions-revoked')
    def test_auth_done_rechecks_role(self):self.run_mode('auth-race-demote')
    def test_auth_done_rechecks_revocation(self):self.run_mode('auth-race-revoke')
    def test_owner_change_closes_that_vm_console(self):self.run_mode('owner-change')

    def test_url_with_extra_query_is_rejected(self):self.run_mode('extra-query')
    def test_requested_port_never_selects_another_listener(self):self.run_mode('port-mismatch')
    def test_not_running_domain_is_rejected(self):self.run_mode('not-running')
    def test_binary_before_authentication_is_rejected(self):self.run_mode('binary-before-auth')
    def test_second_auth_during_authentication_is_rejected(self):self.run_mode('second-auth')
    def test_one_checkpoint_covers_at_most_one_batch(self):self.run_mode('batch-bound')
    def test_stalled_vnc_write_times_out(self):self.run_mode('write-timeout')
                                                                             
    def test_worker_broadcast_stays_on_owner(self):self.run_mode('broadcast-affinity')
    def test_worker_broadcast_queue_is_bounded(self):self.run_mode('broadcast-flood')
    def test_queued_broadcast_released_after_shutdown(self):self.run_mode('broadcast-shutdown')
    def test_slow_tcp_queue_cap(self):self.run_mode('queue-cap')
    def test_nonblocking_partial_writes_preserve_bytes(self):self.run_mode('partial-write')

def _no_core_dump():
                                                                                     
                                                                                   
                                                                                             
    try: resource.setrlimit(resource.RLIMIT_CORE,(1,1))
    except (ValueError,OSError): resource.setrlimit(resource.RLIMIT_CORE,(0,0))

def sanitize():

    os.environ['PCV_VNC_FLAGS']='-fsanitize=address,undefined -fno-sanitize-recover=all '+os.environ.get('PCV_VNC_FLAGS','')
    os.environ.setdefault('PCV_VNC_TEST_SCALE','3')
    os.environ.setdefault('ASAN_OPTIONS','detect_leaks=0')
    unittest.main(argv=sys.argv[:1],verbosity=1)

def mutations():
                                                         
    source=(ROOT/'src/api/ws_server.c').read_text().replace('#include "vnc_proxy.h"',(ROOT/'src/api/vnc_proxy.h').read_text())
    variants={
      'accept-wrong-ack':('gboolean match=!g_strcmp0(nonce,vp->nonce) && !g_strcmp0(seq,expected) && json_object_get_size(object)==3;', 'gboolean match=TRUE; (void)nonce; (void)seq;', 'wrong-ack'),
      'ignore-owner':('if (!name || !subject || strcmp((char *)name, subject)) port = 0;', '(void)subject;', 'owner-projection'),
      'ignore-queue-cap':('length > VNC_QUEUE_CAP - vp->pending->len', 'FALSE', 'queue-cap'),

      'preauth-returned-at-proxy-free':('    g_clear_object(&vp->ws);\n    g_free(vp);','    if (vp->slot) _vnc_preauth_release(vp->slot);\n    g_clear_object(&vp->ws);\n    g_free(vp);','preauth-release-on-finalize'),
      'no-preauth-limit':('if(!slot){','if(!slot){slot=g_new0(VncSlot,1);}if(!slot){','preauth-limit'),

      'no-role-recheck':('|| (gint)now < outcome->role ','','auth-race-demote'),
      'blocking-socket':('SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);', 'SOCK_STREAM | SOCK_CLOEXEC, 0);', 'partial-write'),
                                                                  
      'broadcast-inline':('if (!pcv_ws_dispatch_on_owner(owner, _ws_broadcast_fanout, msg, queued ? _ws_fanout_queued_free : g_free)) {', 'GDestroyNotify keep = _ws_fanout_queued_free; (void)keep; _ws_broadcast_fanout(msg); if (TRUE) {', 'broadcast-affinity'),

      'no-broadcast-queue-cap':('if (queued && !_ws_fanout_slot_take()) {\n        _ws_scoped_free(sc);', 'if (queued && !_ws_fanout_slot_take() && FALSE) {\n        _ws_scoped_free(sc);', 'broadcast-flood'),
      'broadcast-inline-scoped':('if (!pcv_ws_dispatch_on_owner(owner, _ws_broadcast_scoped_fanout, sc, queued ? _ws_scoped_queued_free : _ws_scoped_free)) {', 'GDestroyNotify keep = _ws_scoped_queued_free; (void)keep; _ws_broadcast_scoped_fanout(sc); _ws_scoped_free(sc); if (FALSE) {', 'broadcast-affinity'),
    }
    with tempfile.TemporaryDirectory(prefix='pcv-vnc-flow-mutants-') as directory:
      for name,(old,new,mode) in variants.items():
        assert source.count(old)==1,(name,source.count(old))
        path=Path(directory)/(name+'.c');path.write_text(source.replace(old,new))
        prior=os.environ.get('PCV_VNC_SOURCE');os.environ['PCV_VNC_SOURCE']=str(path)
        try:
          FlowTests.setUpClass()
          result=subprocess.run([str(FlowTests.binary),mode],cwd=ROOT,capture_output=True,text=True,timeout=15,preexec_fn=_no_core_dump)
          assert result.returncode!=0 and re.search(r'assertion failed|ERROR:tests/fixtures/vnc_flow_control.c:.*should be',result.stderr),(name,result.stderr)
          print('REJECT '+name+': '+next(line for line in result.stderr.splitlines() if 'ERROR:tests/fixtures/vnc_flow_control.c:' in line),flush=True)
        finally:
          FlowTests.temp.cleanup()
          if prior is None:os.environ.pop('PCV_VNC_SOURCE',None)
          else:os.environ['PCV_VNC_SOURCE']=prior

if __name__=='__main__':
    if sys.argv[1:]==['--mutations']:mutations()
    elif sys.argv[1:]==['--sanitize']:sanitize()
    else:unittest.main(verbosity=2)
