                                                                  
                             
                                                   
                                                  
                                                                     

  
                                                        
                                                                   
                                                   
  
                                                                 
                                                    
                                                    
                                                    
  
     
                                                        
                              
                                                            
                                                   
                                                                         
                                                                          
                                                    
  
                                              
                                                                             
                                                                 
                                
                                                                         
                                                                              
                                                              
                                                                   
                                                      
  
            
                                                                  
                                                                 
                                                          
                                                    
                                                                              
                                                                                    
                                                                     
                                                                           
                          
  
                                
                                                              
                                                           
                                                                       
                                              
                                           
                                                           
  
              
                                                            
                                                  
                                                                   
                                                           
                                                                
                                       
                                                                  
  
             
                                                                  
                                                                  
                                                                  
                                     
  
                           
                                                                           
                                                             
                                                           
                                                                     
                                                    
                              
  
                         
                                                                             
                                                                          
                                                                           
                                                          
                                                           
  
                    
                                                                   
                                                   
                                                        
                                              
  
                                
                                                               
                                                             
                                                       
                                                        
                                                        
                             
  
               
                                                                  
                                                     
                                                                     
                                                                   
                                                   
                                                         
                                                   
                                                            
  
                                                  
                                                     
                  
                                                          
                                                              
                                             
                                                                               
                                                   
                                                        
                                                     
                                                        
  
        
                                                                              
                                                       
                                                        
                                                                    
                                                            


   

window.PCV = window.PCV || {};
(function(PCV) {

                                    
                                                                
                                                   
                                          
                                                       
                                       
var _lastVmListHash = '';



var _checkedVmSubjects = new Map();
function getCheckedVmSubjects() {
  if (!checkedVms.size) _checkedVmSubjects.clear();
  if (!_checkedVmSubjects.size) {
    checkedVms.forEach(function(i) {
      var v = vmList[i];
      if (v) _checkedVmSubjects.set(v.name, { name: v.name, uuid: v.uuid || '' });
    });
  }
  checkedVms.clear();
  _checkedVmSubjects.forEach(function(subject, name) {
    var index = vmList.findIndex(function(v) { return v.name === name && (v.uuid || '') === subject.uuid; });
    if (index < 0) _checkedVmSubjects.delete(name);
    else checkedVms.add(index);
  });
  return Array.from(_checkedVmSubjects.values()).map(function(v) { return { name: v.name, uuid: v.uuid }; });
}

var _vmSelectionLost = false;
var _VM_DETAIL_TAB_NAMES = ['summary', 'console', 'snapshots', 'performance', 'timeline'];
function replaceVmList(list) {
  var prev = (vmList || [])[selectedVmIndex];
  var idx;
  vmList = window.vmList = list;
  if (prev) {
    idx = list.findIndex(function(v) { return v && v.name === prev.name && (!prev.uuid || v.uuid === prev.uuid); });
    _vmSelectionLost = idx < 0;
  } else {
    idx = selectedVmIndex >= list.length ? 0 : selectedVmIndex;
    if (idx >= 0) _vmSelectionLost = false;
  }
  selectedVmIndex = window.selectedVmIndex = idx;
  if (prev && idx < 0 && _VM_DETAIL_TAB_NAMES.indexOf(currentTab) >= 0) refreshVmDetail();
}

function pinTarget(body, kind, v) {
  if (body && v) body._pcvVmTarget = { kind: kind, name: v.name, uuid: v.uuid || null };
}
function pinnedCurrent(body) {
  return !!body && body.isConnected && PCV.modalCore.currentBody() === body;
}
function pinnedOpen(body) {
  var dialog = body && body.closest('dialog');
  return !!body && body.isConnected && !!dialog && dialog.open;
}
function _pinnedLookup(kind, body) {
  body = body || PCV.modalCore.currentBody();
  if (!pinnedCurrent(body)) return { v: null, lost: false };
  var source = body._pcvVmTarget;
  var kinds = Array.isArray(kind) ? kind : [kind];
  if (!source || kinds.indexOf(source.kind) < 0) return { v: null, lost: false };
  var v = vmList.find(function(item) { return item && item.name === source.name && (!source.uuid || item.uuid === source.uuid); });
  return { v: v || null, lost: !v };
}

function pinnedIdentity(kind, body) {
  body = body || PCV.modalCore.currentBody();
  var source = body && body._pcvVmTarget;
  return source && source.kind === kind ? { name: source.name, uuid: source.uuid } : null;
}
function pinnedPeek(kind, body) { return _pinnedLookup(kind, body).v; }
function pinnedTarget(kind, body) {
  var r = _pinnedLookup(kind, body);
  if (r.lost) toast(_L('VM이 변경되었거나 없어졌습니다. 창을 다시 여세요.', 'VM changed or disappeared. Reopen the dialog.'), false);
  return r.v;
}
var vmViewMode = localStorage.getItem('pcv-vm-view') || 'list';
                                                                
                                                  
                                                    
var _vfValue = '';

function toggleVmView() {
  vmViewMode = vmViewMode === 'list' ? 'card' : 'list';
  localStorage.setItem('pcv-vm-view', vmViewMode);
  render();
}
function setSort(k) {
  if (sortField === k) sortDirection *= -1;
  else { sortField = k; sortDirection = 1; }
  render();
}

function getFiltered() {
  const f = (document.getElementById('vf') || {}).value || '';
  let l = [...vmList];
  if (f) l = l.filter(v => typeof window.fuzzyMatch === 'function' ? window.fuzzyMatch(v.name, f) : v.name.toLowerCase().includes(f.toLowerCase()));
  const memOk = v => typeof v.mem_percent === 'number' && v.mem_percent >= 0;
  l.sort((a, b) => {
    let va, vb;
    if (sortField === 'mem' && memOk(a) !== memOk(b)) return memOk(a) ? -1 : 1;
    if (sortField === 'cpu') { va = vmListCpu(a); vb = vmListCpu(b); if ((va === null) !== (vb === null)) return va === null ? 1 : -1; }
    else if (sortField === 'mem') { va = a.mem_percent || 0; vb = b.mem_percent || 0; }
    else if (sortField === 'state') { va = a.state; vb = b.state; }
    else { va = a.name; vb = b.name; }
    return va < vb ? -sortDirection : va > vb ? sortDirection : 0;
  });
                                  
  const favs = getFavorites();
  l.sort((a, b) => {
    const af = favs.includes(a.name) ? 0 : 1;
    const bf = favs.includes(b.name) ? 0 : 1;
    return af - bf;
  });
  return l;
}

function vmListCpu(v) {
  var recent = PCV.vmdiag ? PCV.vmdiag.recentCpu(v) : null;
  if (typeof recent === 'number' && recent >= 0) return recent;
  return typeof v.live_cpu_pct === 'number' && v.live_cpu_pct >= 0 ? v.live_cpu_pct : null;
}

                                                                     
                                                 
                                                
                                                          
var _renderInFlight = false;

function _syncVmDeleteButton() {
  var btn = document.getElementById('vm-delete');
  if (!btn) return;
  var cur = vmList[selectedVmIndex];
  btn.disabled = !cur;
  btn.title = cur ? cur.name : _L('VM을 선택하세요', 'Select a VM');
}
function render(skipContent) {
  _syncVmDeleteButton();
  if (_renderInFlight) return;
  _renderInFlight = true;
  try { _renderCore(skipContent); } finally { _renderInFlight = false; }
}
function _renderCore(skipContent) {
  if (!document.getElementById('vl')) return;                               
  var selected = getCheckedVmSubjects();
  var bulkDelete = document.getElementById('vm-bulk-delete');
  if (bulkDelete) {
    bulkDelete.disabled = selected.length === 0;
    bulkDelete.textContent = _L('일괄 삭제', 'Bulk delete') + ' (' + selected.length + ')';
  }
  var stopSelected = document.getElementById('bbtn');
  if (stopSelected) stopSelected.style.display = selected.length ? 'inline' : 'none';


  var listErr = window.vmListError || null;
  var newHash = vmList.map(function(v){return v.name+v.uuid+v.state+vmListCpu(v);}).join('|') + ':' + Array.from(checkedVms).join(',') +
    (listErr ? ':E:' + (listErr.code || '') + (listErr.message || '') : '') + ':S:' + _vmScopeKey();
  if (skipContent && newHash === _lastVmListHash) return;
  _lastVmListHash = newHash;
  const l = getFiltered();
  const favs = getFavorites();
                                   

  var listErrNode = null;
  if (listErr) {
    listErrNode = PCV.uxlib.msg('err', { tag: 'div', cls: 'vm-list-error', size: '12px', style: 'padding:6px 8px' },
      _L('VM 목록을 불러오지 못했습니다', 'Unable to load the VM list') +
      ' (' + (listErr.message || ('HTTP ' + listErr.code)) + ')' +
      (vmList.length ? _L(' — 마지막으로 받은 목록을 표시합니다', ' — showing the last loaded list') : ''));
    listErrNode.setAttribute('role', 'alert');
    if (!vmList.length) {
      var _vlErr = document.getElementById('vl');
      PCV.uxlib.clearEl(_vlErr);
      _vlErr.appendChild(listErrNode);
      document.getElementById('vc').textContent = '—';
      return;
    }
  }

  if (l.length === 0 && typeof emptyStatePro === 'function') {
    var _vl = document.getElementById('vl');
    PCV.uxlib.clearEl(_vl);
    if (listErrNode) _vl.appendChild(listErrNode);
    var _es = vmScopeEmptyState();
    _vl.appendChild(emptyStatePro({
      icon: '&#128187;',
      title: _es.title,
      desc: _es.desc,
      ctaLabel: _L('+ VM 만들기', '+ Create VM'),
      ctaAction: 'showCreate()'
    }));
    return;
  }
  var el = PCV.uxlib.el;
  var parts = [];
  if (listErrNode) parts.push(listErrNode);
  parts.push(el('div', { class: 'flex gap-4 mb-8 justify-end' },
    el('button', { class: 'btn ' + (vmViewMode === 'list' ? 'btn-g' : '') + ' btn-xs', onclick: 'toggleVmView()' }, '☰ ' + _L('목록', 'List')),
    el('button', { class: 'btn ' + (vmViewMode === 'card' ? 'btn-g' : '') + ' btn-xs', onclick: 'toggleVmView()' }, '▦ ' + _L('카드', 'Card')),
    el('button', { class: 'btn', onclick: 'showVmCompare()' }, _L('비교', 'Compare')),
    el('button', { class: 'btn', onclick: 'showBulkActions()', 'data-role': 'OPERATOR,ADMIN' }, _L('일괄 작업', 'Bulk'))));
  if (vmViewMode === 'card') {
                                                                
                                                            
                                                                            
                                                             
                                                                       
                                                                
                                                            
                                                                
    var cardGrid = el('div', { class: 'sg grid-3' });
    l.forEach(function(v, ri) {
      var on = v.state === 'running';
      var cp = vmListCpu(v);
      var mp = typeof v.mem_percent === 'number' && v.mem_percent >= 0 ? v.mem_percent : null;
      cardGrid.appendChild(el('div', { class: 'hc', draggable: 'true', ondragstart: "event.dataTransfer.setData('text/plain','" + v.name + "')", style: 'cursor:grab;border-left:3px solid ' + (on ? 'var(--st-ok)' : 'var(--st-idle)'), onclick: 'selectedVmIndex=' + vmList.indexOf(v) + ";window.navigateTo('summary')" },
        el('div', { class: 'flex items-center gap-6 mb-6' },
          el('input', { type: 'checkbox', checked: checkedVms.has(vmList.indexOf(v)) ? '' : null,
            'aria-label': _L('선택: ', 'Select ') + v.name,
            onClick: function(e) { e.stopPropagation(); toggleChk(vmList.findIndex(function(current) {
              return current.name === v.name && current.uuid === v.uuid;
            })); } }),
          HN.statusDot(on ? 'ok' : 'idle', { glow: on }),
          el('b', null, v.name)),
        el('div', { class: 'flex gap-8 text-11' },
          el('div', { class: 'flex-1' }, el('div', { class: 'color-muted' }, 'CPU ' + (cp === null ? '—' : cp.toFixed(1) + '%')), HN.gauge({ value: cp, warn: 80, crit: 95, inline: true })),
          el('div', { class: 'flex-1' }, el('div', { class: 'color-muted' }, 'MEM ' + (mp === null ? '\u2014' : mp.toFixed(1) + '%')), mp === null ? null : HN.gauge({ value: mp, warn: 80, crit: 95, inline: true }))),
        el('div', { class: 'flex gap-8 mt-6 text-xs color-muted' },
          el('span', null, (v.vcpu || '?') + ' vCPU'),
          el('span', null, (v.memory_mb || '?') + ' MB'),
          el('span', null, HN.statusPill(on ? 'ok' : 'idle', String(v.state || '?').toUpperCase())))));
    });
    parts.push(cardGrid);
                                                   
    parts.push(el('h3', { style: 'margin:16px 0 8px' }, _L('마이그레이션 대상 노드', 'Migration Target Nodes')));
    var nodeGrid = el('div', { class: 'sg grid-3' });
    var nodes = (typeof MON_NODES !== 'undefined' && MON_NODES) ? MON_NODES : [{name:'Node1',ip:'localhost'}];
    nodes.forEach(function(nd) {
      nodeGrid.appendChild(el('div', { class: 'hc', style: 'text-align:center;padding:20px;border:2px dashed var(--border);transition:border-color 0.2s', ondragover: "event.preventDefault();this.style.borderColor='var(--accent)'", ondragleave: "this.style.borderColor='var(--border)'", ondrop: "event.preventDefault();this.style.borderColor='var(--border)';vmMigrateDrop(event.dataTransfer.getData('text/plain'),'" + nd.ip + "','" + nd.name + "')" },
        el('div', { style: 'font-size:24px;margin-bottom:6px' }, '🖥'),
        el('div', { class: 'text-13 font-600' }, nd.name),
        el('div', { class: 'color-muted text-xs' }, nd.ip)));
    });
    parts.push(nodeGrid);
  } else {
    l.forEach((v, i) => {
      const ri = vmList.indexOf(v);
      const on = v.state === 'running';
      const cp = vmListCpu(v);
      const c = cp > 85 ? 'var(--red)' : cp > 60 ? 'var(--yellow)' : 'var(--green)';
      const star = favs.includes(v.name) ? '★' : '☆';
      parts.push(el('div', { class: 'vi ' + (ri === selectedVmIndex ? 'active' : ''), onclick: 'selectedVmIndex=' + ri + ";window.navigateTo(localStorage.getItem('pcv-last-vm-tab')||'summary')", oncontextmenu: 'showCtx(event,' + ri + ')' },
        el('input', { type: 'checkbox', checked: checkedVms.has(ri) ? '' : null, 'aria-label': 'Select ' + v.name,
          onClick: function(e) { e.stopPropagation(); toggleChk(vmList.findIndex(function(current) {
            return current.name === v.name && current.uuid === v.uuid;
          })); } }),
        el('span', { class: 'fav-star', onclick: "event.stopPropagation();toggleFavorite('" + escapeAttr(v.name) + "')", title: 'Favorite' }, star),
        HN.statusDot(on ? 'ok' : 'idle', { glow: on }),
        el('span', { class: 'nm' }, v.name),
        el('span', { class: 'mini-bar' }, el('span', { class: 'mini-fill pcv-bar-fill-inline', style: '--bw:' + (cp || 0) + '%;--bc:' + c })),
        el('span', { class: 'st' }, cp === null ? '—' : cp.toFixed(0) + '%'),
        el('canvas', { class: 'vm-spark', id: 'spark-' + v.name, width: '40', height: '14', style: 'vertical-align:middle;margin-left:4px' })));
    });
  }
  var vl = document.getElementById('vl');
  PCV.uxlib.clearEl(vl);
  vl.appendChild(PCV.uxlib.frag(parts));
                           
  setTimeout(function() {
    vmList.forEach(function(v) {
      var canvas = document.getElementById('spark-' + v.name);
      if (!canvas) return;
      var hist = (PCV.metrics ? PCV.metrics.window('vm.' + v.name + '.cpu', '15m') : []).map(function (s) { return s.v; });
      if (hist.length < 2) return;
      var ctx = canvas.getContext('2d');
      var w = canvas.width, ht = canvas.height;
      ctx.clearRect(0, 0, w, ht);
      ctx.strokeStyle = 'rgba(0,240,255,0.6)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      for (var si = 0; si < hist.length; si++) {
        var x = (si / (hist.length - 1)) * w;
        var y = ht - (hist[si] / 100) * ht;
        if (si === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
      }
      ctx.stroke();
    });
  }, 50);
  document.getElementById('vc').textContent = vmList.length;
  document.getElementById('bbtn').style.display = checkedVms.size > 0 ? 'inline' : 'none';
  if (typeof applyRoleVisibility === 'function') applyRoleVisibility(window.currentUser && window.currentUser.role);
}



function toggleChk(i) {
  getCheckedVmSubjects();
  var v = vmList[i];
  if (!v) return;
  if (_checkedVmSubjects.has(v.name)) { _checkedVmSubjects.delete(v.name); checkedVms.delete(i); }
  else { _checkedVmSubjects.set(v.name, { name: v.name, uuid: v.uuid || '' }); checkedVms.add(i); }
  render();
}

   
                                                                   
  
                                                             
                                                    
                                                  
                                                              
  
               
                                                    
                                                                         
                                                    
          
                                                       
                                                            
                                                           
   
async function bulkStop() {
  if (!await customConfirm(t('btn.stop_selected'), 'Stop ' + checkedVms.size + ' VMs?')) return;

  var subjects = getCheckedVmSubjects();
  var total = subjects.length;
  var failed = [];
  for (const s of subjects) {
    if (!vmList.some(function(v) { return v.name === s.name && (v.uuid || '') === s.uuid; })) {
      failed.push(s.name + ': VM changed or disappeared'); continue;
    }
    const r = await fetchPost(EP.VM_STOP(s.name), {});
    if (r && r.error) { failed.push(s.name + ': ' + (r.error.message || '')); continue; }
    addEvt('VM Bulk stop — ' + s.name);
  }
  checkedVms.clear();
  if (failed.length) toast(failed.length + ' / ' + total + ' stop failed', false);
  setTimeout(loadAll, 1500);
}

                                  
                                                     
                                                      
                                                                      
                                                 
                                        
              
                                                
                                         
document.addEventListener('keydown', function(e) {
  if (e.defaultPrevented) return;
  if (e.target.closest && e.target.closest('button, a, input, select, textarea, [role="button"], [role="link"], [role="menuitem"], [role="tab"]')) return;
  if (e.target.tagName === 'INPUT' || e.target.tagName === 'TEXTAREA' || e.target.tagName === 'SELECT') return;
  if (currentTab !== 'summary' && currentTab !== 'dashboard' && currentTab !== 'console' && currentTab !== 'snapshots' && currentTab !== 'performance') return;
  if (e.key === 'ArrowDown' || e.key === 'j') {
    e.preventDefault();
    if (selectedVmIndex < vmList.length - 1) { selectedVmIndex++; render(); refreshVmDetail(); }
  } else if (e.key === 'ArrowUp' || e.key === 'k') {
    e.preventDefault();
    if (selectedVmIndex > 0) { selectedVmIndex--; render(); refreshVmDetail(); }
  } else if (e.key === 'Enter') {
    e.preventDefault();
    navigateTo('summary');
  }
});

                                                                                

                          
   
                                    
  
                                
  
                                                                            
                                                                  
                                                    
                                  
  
               
                                                        
                                                        
                                                       
   
function showCtx(e, i) {
  e.preventDefault();
  selectedVmIndex = i;
  const m = document.getElementById('ctx');
  const subjectOf = function() { return vmList[i] && { name: vmList[i].name, uuid: vmList[i].uuid }; };
  const pinned = subjectOf();

  const indexOfPinned = function() { return _vmPinnedIndex(pinned); };
  const deleteSubject = pinned;
                                                              
                                                       
                                                       
  var el = PCV.uxlib.el, frag = PCV.uxlib.frag, clearEl = PCV.uxlib.clearEl;
  var sep = function() { return el('div', { class: 'sep' }); };
  var ci = function(label, onClick, role) {
    var attrs = { class: 'ci', onClick: onClick };
    if (role) attrs['data-role'] = role;
    return el('div', attrs, label);
  };
  clearEl(m);
  m.appendChild(frag(
    ci('▶ ' + t('power.start'), function() { window.vmPower('start'); }, 'OPERATOR,ADMIN'),
    ci('■ ' + t('power.stop'), function() { window.vmPower('stop'); }, 'OPERATOR,ADMIN'),
    sep(),
    ci('📷 ' + t('vm.snapshot'), function() { window.showSnap(); }, 'OPERATOR,ADMIN'),
    ci('⚙ ' + t('vm.settings'), function() { window.showSettings(); }, 'OPERATOR,ADMIN'),
    ci('✎ ' + _L('이름 변경', 'Rename'), function() { window.showRenameVm(); }, 'OPERATOR,ADMIN'),
    ci('🖨 VNC', function() { window.showVnc(); }, 'OPERATOR,ADMIN'),
    sep(),
    ci('📌 Memory Stats', function() { window.showMemStats(); }),
    ci('⚙ CPU Stats', function() { window.showCpuStats(); }),
    ci('💾 Disk Resize', function() { window.showDiskLiveResize(); }, 'OPERATOR,ADMIN'),
    ci('💬 Guest Agent', function() { window.showGuestAgent(); }, 'OPERATOR,ADMIN'),
    sep(),
    ci('🌐 NIC', function() { window.showNicMgr(); }, 'OPERATOR,ADMIN'),
    ci('📋 Clone', function() { var k = indexOfPinned(); if (k >= 0) window.vmClone(k); }, 'OPERATOR,ADMIN'),
    ci('📦 Export OVA', function() { var k = indexOfPinned(); if (k >= 0) window.vmExportOva(k); }, 'ADMIN'),
    sep(),
    ci('❌ ' + t('btn.delete'), function() { if (deleteSubject) PCV.vm.vmDel(deleteSubject); }, 'OPERATOR,ADMIN')
  ));
  if (typeof applyRoleVisibility === 'function') applyRoleVisibility(window.currentUser && window.currentUser.role);
  m.style.display = 'block';
  m.style.left = e.pageX + 'px';
  m.style.top = e.pageY + 'px';
  render();

  if (['summary', 'snapshots', 'performance', 'timeline'].indexOf(currentTab) >= 0) refreshVmDetail();
}

function _vmStripCidr(v) {
  return String(v || '').split('/')[0];
}

function _vmNetSource(nic) {
  return nic.bridge || nic.source || nic.network || nic.type || '-';
}

function _vmNetworkMap(networks) {
  var map = {};
  (networks || []).forEach(function(n) {
    if (n && n.name) map[n.name] = n;
  });
  return map;
}

function _vmNicDns(nic, netMap) {
  var raw = String((nic && nic.dns) || '').trim();
  if (raw && raw !== 'off') return raw;
  if (raw === 'off') return PCV.uxlib.el('span', { class: 'color-muted' }, 'OFF');

  var source = _vmNetSource(nic);
  var meta = netMap[source];
  if (meta && meta.dhcp && meta.ip_cidr)
    return _vmStripCidr(meta.ip_cidr);
  return '-';
}

function _vmRenderNicDetails(nics, networks, v) {
  var el = PCV.uxlib.el;
  var netMap = _vmNetworkMap(networks);
  if (!Array.isArray(nics) || nics.length === 0) {
    var count = v && v.network_count ? String(v.network_count) : '0';
    return el('div', { class: 'color-muted text-xs', style: 'margin-top:8px' },
      count === '0' ? _L('할당된 NIC 없음', 'No assigned NICs')
                    : _L('NIC 상세 조회 불가', 'NIC details unavailable'));
  }

  var wrap = el('div', { style: 'margin-top:8px;border-top:1px solid var(--border);padding-top:6px' });
  nics.forEach(function(nic, idx) {
    var source = _vmNetSource(nic);
    var ip = nic.ip || '';
    var model = nic.model || 'virtio';
    var mac = nic.mac || '-';
    var target = nic.target ? ' / ' + nic.target : '';
    wrap.appendChild(el('div', { style: 'padding:5px 0;border-bottom:1px solid rgba(255,255,255,.06)' },
      HN.row('NIC ' + (idx + 1), [el('span', { class: 'color-accent' }, source), ' ', el('span', { class: 'color-muted text-xs' }, model + target)]),
      HN.row('MAC', el('span', { class: 'text-xs' }, mac)),
      HN.row('IP', ip ? el('span', { class: 'color-green' }, ip) : el('span', { class: 'color-muted' }, '-')),
      HN.row('DNS', _vmNicDns(nic, netMap))));
  });
  return wrap;
}

function _vmPrimaryNicValue(nics, field) {
  if (!Array.isArray(nics)) return '';
  for (var i = 0; i < nics.length; i++) {
    if (nics[i] && nics[i][field]) return nics[i][field];
  }
  return '';
}

                        
   
                                                                     
  
                                                        
                                                         
  
                                                                  
                                                          
                                                           
                                                   
                                      
  
                                                                   
                                                     
                                                          
                         
  
                                                                     
                                                             
                                                       
                                           
   
async function renderSummary(b, v) {
  var gen = b._pcvSummaryGen = (b._pcvSummaryGen || 0) + 1;
  if (!v) {
    b._pcvSummaryKey = null;
    b._pcvSummaryParts = null;
    _vmRenderNoSelection(b);
    return;
  }
  const on = v.state === 'running';
  var key = v.name + '\u0000' + (v.uuid || '');
  var parts = b._pcvSummaryParts;
  if (b._pcvSummaryKey !== key || !parts || !b.contains(parts.actions)) {
    parts = _vmBuildSummarySkeleton(b, v);
    b._pcvSummaryKey = key;
    b._pcvSummaryParts = parts;
    b._pcvSummaryPinned = parts.pinned;
  }

                           
  var metrics = {};
  var nics = [];
  var networks = [];
  var summaryReqs = [
    on ? fetchGet(EP.VM_DETAIL(v.name)) : Promise.resolve({}),
    fetchGet(EP.VM_NICS(v.name)),
    fetchGet(EP.NET_LIST())
  ];
  var summaryResults = await Promise.allSettled(summaryReqs);

  if (b._pcvSummaryGen !== gen || b._pcvSummaryKey !== key || !b.isConnected || !b.contains(parts.data)) return;
  if (summaryResults[0].status === 'fulfilled')
    metrics = unwrapData(summaryResults[0].value) || summaryResults[0].value || {};
  if (summaryResults[1].status === 'fulfilled')
    nics = unwrapList(summaryResults[1].value);
  if (summaryResults[2].status === 'fulfilled')
    networks = unwrapList(summaryResults[2].value);

  var cpuPct = typeof metrics.cpu === 'number' && metrics.cpu >= 0 ? metrics.cpu : (typeof v.live_cpu_pct === 'number' && v.live_cpu_pct >= 0 ? v.live_cpu_pct : null);

  var memPct = typeof metrics.mem === 'number' && metrics.mem >= 0 ? metrics.mem : (typeof v.mem_percent === 'number' && v.mem_percent >= 0 ? v.mem_percent : null);
  var vcpu = metrics.vcpu || v.vcpu || '-';
  var memMb = metrics.memory_mb || v.memory_mb || '-';
  var diskRd = metrics.disk_rd || v.disk_rd || 0;
  var diskWr = metrics.disk_wr || v.disk_wr || 0;
  var netRx = metrics.net_rx || v.net_rx || 0;
  var netTx = metrics.net_tx || v.net_tx || 0;
  var primaryIp = _vmPrimaryNicValue(nics, 'ip') || v.ip || '-';
  var primaryDns = nics.length ? _vmNicDns(nics[0], _vmNetworkMap(networks)) : '-';

  parts.diskBtn.style.display = on ? '' : 'none';
  var diskUsageAction = PCV.uxlib.el('span', { class: 'color-muted text-xs' },
    on ? _L('헤더의 [디스크 사용량]', 'Use the Disk Usage button in the header') : _L('실행 중인 VM에서 확인 가능', 'Available while running'));

                                            
  if (cpuPct !== null) v.live_cpu_pct = cpuPct;
  if (memPct !== null) v.mem_percent = memPct;
  v.vcpu = vcpu;
  v.memory_mb = memMb;
  v.ip = primaryIp;

  const cpuHi = cpuPct > 85;
  var el = PCV.uxlib.el;
  _vmFillSummaryHeader(parts.head, v, cpuHi);
  var cards = [
    HN.card('💻 System', [
      HN.row('Guest OS', 'Linux (KVM)'),
      HN.row('UUID', el('span', { class: 'text-xs' }, v.uuid || '-')),
      HN.row(_L('부트', 'Boot'), (v.boot_mode || 'bios').toUpperCase()),
      HN.row(_L('자동시작', 'Auto Start'), v.auto_start ? HN.statusPill('ok', 'ON') : HN.statusPill('idle', 'OFF'))
    ]),
    HN.card('⚙ CPU', [
      HN.row('vCPU', String(vcpu)),
      HN.row(_L('사용률', 'Usage'), el('span', { class: cpuPct === null ? 'color-muted' : (cpuHi ? 'color-red' : 'color-green') }, cpuPct === null ? '—' : cpuPct.toFixed(1) + '%')),
      HN.gauge({ value: cpuPct, warn: 80, crit: 95, inline: true })
    ]),
    HN.card('📌 ' + _L('메모리', 'Memory'), [
      HN.row(_L('할당', 'Allocated'), String(memMb) + ' MB'),
      HN.row(_L('사용률', 'Usage'), memPct === null ? '\u2014' : memPct.toFixed(1) + '%'),
      memPct === null ? el('div', { class: 'stat-label' }, _L('게스트 메모리 통계 없음', 'No guest memory stats')) : HN.gauge({ value: memPct, warn: 80, crit: 95, inline: true })
    ]),
    HN.card('💾 ' + _L('스토리지', 'Storage'), [
      HN.row(_L('타입', 'Type'), HN.statusPill('idle', String(v.storage_type || '-').toUpperCase())),
      HN.row(_L('포맷', 'Format'), v.disk_format || '-'),
      HN.row(_L('경로', 'Path'), el('span', { class: 'text-xs' }, v.disk_path || '-')),
      HN.row(_L('게스트 사용량', 'Guest Usage'), diskUsageAction),
      HN.row(_L('스냅샷', 'Snapshots'), String(v.snapshot_count || 0)),
      HN.row('NIC', String(v.network_count || 0))
    ]),
    HN.card('💾 Disk I/O', [

      HN.row(_L('읽기(누적)', 'Read (cumulative)'), el('span', { class: 'color-cyan' }, formatBytes(diskRd))),
      HN.row(_L('쓰기(누적)', 'Write (cumulative)'), el('span', { class: 'color-peach' }, formatBytes(diskWr))),
      HN.row(_L('읽기 요청(누적)', 'Read requests (cumulative)'), el('span', { class: 'color-cyan' }, (metrics.disk_rd_req || 0).toLocaleString())),
      HN.row(_L('쓰기 요청(누적)', 'Write requests (cumulative)'), el('span', { class: 'color-peach' }, (metrics.disk_wr_req || 0).toLocaleString()))
    ]),
    el('div', { class: 'hc glitch-panel' },
      el('h4', null, '🌐 ' + _L('네트워크', 'Network')),
      HN.row(_L('수신(누적)', 'RX (cumulative)'), el('span', { class: 'color-yellow' }, formatBytes(netRx))),
      HN.row(_L('송신(누적)', 'TX (cumulative)'), el('span', { class: 'color-yellow' }, formatBytes(netTx))),
      HN.row('IP', primaryIp && primaryIp !== '-' ? el('span', { class: 'color-green' }, primaryIp) : el('span', { class: 'color-muted' }, '-')),
      HN.row('DNS', primaryDns),
      HN.row(_L('수신 패킷(누적)', 'RX packets (cumulative)'), el('span', { class: 'color-muted' }, (metrics.net_rx_pkts || 0).toLocaleString())),
      HN.row(_L('송신 패킷(누적)', 'TX packets (cumulative)'), el('span', { class: 'color-muted' }, (metrics.net_tx_pkts || 0).toLocaleString())),
      _vmRenderNicDetails(nics, networks, v))
  ];

  PCV.uxlib.clearEl(parts.data);
  cards.forEach(function(card) { parts.data.appendChild(card); });
  if (typeof applyRoleVisibility === 'function') {
    applyRoleVisibility(window.currentUser && window.currentUser.role);
  }
}

function _vmFillSummaryHeader(head, v, cpuHi) {
  var el = PCV.uxlib.el;
  var on = v.state === 'running';
  PCV.uxlib.clearEl(head);
  head.appendChild(el('span', { class: 'neon-blink color-accent' }, '>>'));
  head.appendChild(el('h2', { style: 'font-family:var(--font-display);font-size:16px;letter-spacing:.05em' }, v.name));
  head.appendChild(HN.statusPill(cpuHi ? 'warn' : (on ? 'ok' : 'idle'), String(v.state || '?').toUpperCase() + (cpuHi ? ' [HIGH_LOAD]' : '')));
}

function _vmPinnedIndex(pinned) {
  var k = pinned ? vmList.findIndex(function(v) { return v.name === pinned.name && (!pinned.uuid || v.uuid === pinned.uuid); }) : -1;
  if (k < 0) toast(_L('VM이 변경되었거나 없어졌습니다.', 'VM changed or disappeared.'), false);
  return k;
}

function _vmRenderNoSelection(b) {
  PCV.uxlib.clearEl(b);
  if (_vmSelectionLost && selectedVmIndex < 0) {
    b.appendChild(PCV.uxlib.msg('muted', { tag: 'p' }, _L('선택한 VM이 목록에 없습니다. 목록에서 다시 고르세요.', 'The selected VM is no longer listed. Pick a VM from the list.')));
  } else b.appendChild(PCV.uxlib.msg('muted', { tag: 'p' }, t('vm.select')));
}

function _vmBuildSummarySkeleton(b, v) {
  var el = PCV.uxlib.el;
  var pinned = { name: v.name, uuid: v.uuid || '' };
  var call = function(fn) { return function() { window[fn](); }; };
  var btn = function(cls, label, onclick, role, cmd) {
    return el('button', { class: cls, onclick: onclick, 'data-role': role || null, 'data-cmd': cmd }, label);
  };
  var power = function(a, cls, label) {
    return btn(cls, label, function() { window.vmPower(a, pinned); }, null, "vmPower('" + a + "')");
  };

  var head = el('div', { class: 'flex gap-10 items-center mb-14' });
  var title = el('div', { class: 'flex gap-10 items-center', style: 'display:contents' });
  var diskBtn = el('button', { class: 'btn btn-xs', style: 'margin-left:auto' + (v.state === 'running' ? '' : ';display:none'),
    onclick: call('showVmDiskUsage') }, '📊 ' + _L('디스크 사용량', 'Disk Usage'));
  head.appendChild(title);
  head.appendChild(diskBtn);
  var data = el('div', { style: 'display:contents' });
  var actions = el('div', { class: 'hc', style: 'grid-column:1/-1' },
    el('h4', null, _L('작업', 'Actions')),
    el('div', { class: 'flex gap-4 flex-wrap mb-8', 'data-role': 'OPERATOR,ADMIN' },
      power('start', 'btn btn-g', '▶ ' + t('power.start')),
      power('suspend', 'btn', '❚❚ ' + t('power.pause')),
      power('resume', 'btn', '▶▶ ' + t('power.resume')),
      power('stop', 'btn btn-r', '■ ' + t('power.stop'))),
    el('div', { style: 'display:grid;grid-template-columns:repeat(auto-fill,minmax(100px,1fr));gap:4px' },
      btn('btn', t('vm.snapshot'), call('showSnap'), 'OPERATOR,ADMIN', 'showSnap()'),
      btn('btn', t('vm.settings'), call('showSettings'), 'OPERATOR,ADMIN', 'showSettings()'),
      btn('btn', '✎ ' + _L('이름', 'Rename'), call('showRenameVm'), 'OPERATOR,ADMIN', 'showRenameVm()'),
      btn('btn', 'NIC', call('showNicMgr'), 'OPERATOR,ADMIN', 'showNicMgr()'),
      btn('btn', '📋 Clone', function() { var k = _vmPinnedIndex(pinned); if (k >= 0) window.vmClone(k); }, 'OPERATOR,ADMIN', 'vmClone()'),
      btn('btn', '📦 Export', function() { var k = _vmPinnedIndex(pinned); if (k >= 0) window.vmExportOva(k); }, 'ADMIN', 'vmExportOva()'),
      btn('btn', '📥 Import', call('showImportOva'), 'OPERATOR,ADMIN', 'showImportOva()'),
      btn('btn', '📌 Mem', call('showMemStats'), null, 'showMemStats()'),
      btn('btn', '⚙ CPU', call('showCpuStats'), null, 'showCpuStats()'),
      btn('btn', '📊 ' + _L('디스크 사용량', 'Disk Usage'), call('showVmDiskUsage'), null, 'showVmDiskUsage()'),
      btn('btn', '💾 Disk', call('showDiskLiveResize'), 'OPERATOR,ADMIN', 'showDiskLiveResize()'),
      btn('btn', '⚙ I/O', call('showBlkioEditor'), 'OPERATOR,ADMIN', 'showBlkioEditor()'),
      btn('btn', '💬 Agent', call('showGuestAgent'), 'OPERATOR,ADMIN', 'showGuestAgent()')));
  PCV.uxlib.clearEl(b);
  b.appendChild(head);
  b.appendChild(el('div', { class: 'sg' }, actions, data));
  _vmFillSummaryHeader(title, v, false);
  if (typeof applyRoleVisibility === 'function') {
    applyRoleVisibility(window.currentUser && window.currentUser.role);
  }
  return { head: title, data: data, actions: actions, diskBtn: diskBtn, pinned: pinned };
}

                                     
                                                                   
                                                       
                                                           
var VM_DETAIL_TABS = [
  { t: 'summary', ko: '요약', en: 'Summary' },
  { t: 'console', ko: '콘솔', en: 'Console' },
  { t: 'snapshots', ko: '스냅샷', en: 'Snapshots' },
  { t: 'performance', ko: '성능', en: 'Performance' },
  { t: 'timeline', ko: '운영 타임라인', en: 'Timeline' }
];
var _vmTabFocusIntent = null;

function _navigateVmTab(tab) {
  navigateTo(tab, {
                                                                  
                                                            
                                                  
    before: function() {
      _vmTabFocusIntent = { tab: tab, generation: (window._navGeneration || 0) + 1 };
    }
  });
}

function _vmTabKeydown(event) {
  var tabs = Array.from(event.currentTarget.closest('[role="tablist"]').querySelectorAll('[role="tab"]'));
  var index = tabs.indexOf(event.currentTarget);
  var next = null;
  if (event.key === 'ArrowRight') next = tabs[(index + 1) % tabs.length];
  else if (event.key === 'ArrowLeft') next = tabs[(index - 1 + tabs.length) % tabs.length];
  else if (event.key === 'Home') next = tabs[0];
  else if (event.key === 'End') next = tabs[tabs.length - 1];
  if (!next) return;
  event.preventDefault();
  next.focus();
  next.click();
}
                                                           
                                                                
                                                              
function _vmDetailFns() {
  return { summary: window.renderSummary, console: window.renderConsole,
    snapshots: window.renderSnapshots, performance: window.renderPerformance,
    timeline: window.renderTimeline };
}
function refreshVmDetail() {
  var d = document.getElementById('vm-detail');
  if (!d) return;
  var fn = _vmDetailFns()[currentTab];
  if (!fn) return;

  if (currentTab !== 'summary') PCV.uxlib.clearEl(d);
  var result = fn(d, vmList[selectedVmIndex]);
  if (result && typeof result.catch === 'function') result.catch(function () {});
}

function renderVmScreen(b, v, tab) {
  var el = PCV.uxlib.el;
  PCV.uxlib.clearEl(b);
  var left = el('div', { class: 'vm-screen-left' },
    el('div', { class: 'sb-head' },
      el('span', null, _L('VM 자산', 'VM Inventory')),
      el('span', { id: 'vc' }, String(vmList.length))),
    el('div', { style: 'padding:4px 8px' },
      el('input', { class: 'sb-search', id: 'vf', value: _vfValue, placeholder: _L('이름으로 찾기', 'Filter by name'),
        onInput: function (e) { _vfValue = e.target.value; render(); },
        'aria-label': _L('VM 이름으로 찾기', 'Filter VMs by name') }),
      el('div', { class: 'flex gap-6', style: 'justify-content:center' },
        el('span', { class: 'sb-sort', onclick: "setSort('name')", role: 'button', tabindex: '0' }, _L('이름', 'Name')),
        el('span', { class: 'sb-sort', onclick: "setSort('cpu')", role: 'button', tabindex: '0' }, 'CPU'),
        el('span', { class: 'sb-sort', onclick: "setSort('mem')", role: 'button', tabindex: '0' }, 'MEM'),
        el('span', { class: 'sb-sort', onclick: "setSort('state')", role: 'button', tabindex: '0' }, _L('상태', 'State')))),
    el('div', { class: 'vm-list', id: 'vl', role: 'region', 'aria-label': 'Virtual machines' }),
    el('button', { class: 'tb', id: 'bbtn', onclick: 'bulkStop()', style: 'display:none;margin:6px 8px', 'data-role': 'OPERATOR,ADMIN' }, _L('선택 항목 중지', 'Stop selected')),
    el('div', { style: 'margin:6px 8px', 'data-role': 'OPERATOR,ADMIN' },
      el('button', { class: 'btn btn-r w-full', id: 'vm-bulk-delete', disabled: true,
        style: 'min-height:40px', 'aria-describedby': 'vm-delete-selection-hint',
        onClick: function() { PCV.vm.bulkDelete(); } }, _L('일괄 삭제', 'Bulk delete') + ' (0)'),
      el('p', { id: 'vm-delete-selection-hint', class: 'text-xs color-muted mt-6' },
        _L('체크박스로 삭제할 VM을 선택하세요.', 'Select VMs to delete using the checkboxes.'))));
  var strip = el('div', { class: 'vm-tabstrip flex', role: 'tablist', 'aria-label': _L('VM 상세', 'VM details'), style: 'border-bottom:1px solid var(--border);padding:0 10px;gap:2px' },
    VM_DETAIL_TABS.map(function (d) {
      var on = d.t === tab;
      return el('button', {
        id: 'vm-tab-' + d.t, 'data-t': d.t, type: 'button', role: 'tab',
        tabindex: on ? '0' : '-1', 'aria-selected': on ? 'true' : 'false', 'aria-controls': 'vm-detail',
        onClick: function () { _navigateVmTab(d.t); }, onKeyDown: _vmTabKeydown,
        style: 'padding:9px 14px;font-size:13px;cursor:pointer;background:none;border-top:0;border-right:0;border-left:0;border-bottom:2px solid ' + (on ? 'var(--accent)' : 'transparent') + ';color:' + (on ? 'var(--accent)' : 'var(--fg2)') + ';font-weight:' + (on ? '600' : '400')
      }, _L(d.ko, d.en));
    }));
  var detail = el('div', { id: 'vm-detail', role: 'tabpanel', 'aria-labelledby': 'vm-tab-' + tab, style: 'flex:1;min-width:0;overflow-y:auto' });
                                                                
                                                       
                                                 
  var pagehead = HN.pagehead({
    title: _L('가상 머신', 'Virtual Machines'),
    desc: _L('노드의 VM 자산과 전원 상태를 한 화면에서 관리합니다.', 'Manage this node’s VM inventory and power state in one place.'),
    actions: [
      el('button', { class: 'btn btn-primary', onclick: 'showCreate()', 'data-role': 'OPERATOR,ADMIN' }, '+ ' + _L('새 VM', 'New VM')),
      el('button', { class: 'btn', onclick: 'showSnap()', 'data-role': 'OPERATOR,ADMIN' }, _L('스냅샷', 'Snapshots')),

      el('button', { class: 'btn btn-r', id: 'vm-delete', style: 'min-height:40px', disabled: !v,
        title: v ? v.name : _L('VM을 선택하세요', 'Select a VM'), 'data-role': 'OPERATOR,ADMIN',
        onClick: function() {
          var cur = vmList[selectedVmIndex];
          if (cur) PCV.vm.vmDel({ name: cur.name, uuid: cur.uuid || '' });
        } }, _L('VM 삭제', 'Delete VM'))
    ]
  });
  b.appendChild(el('div', { style: 'display:flex;flex-direction:column;height:100%;min-height:0' },
    pagehead,
    el('div', { class: 'vm-screen flex', style: 'flex:1;min-height:0' },
      left,
      el('div', { class: 'vm-screen-right', style: 'flex:1;display:flex;flex-direction:column;min-width:0' }, strip, detail))));
  render();               
  var fn = _vmDetailFns()[tab] || window.renderSummary;
  var result = fn(detail, v);
  var focusIntent = _vmTabFocusIntent;
  _vmTabFocusIntent = null;
  if (focusIntent && focusIntent.tab === tab &&
      focusIntent.generation === (window._navGeneration || 0)) {
    var focusedTab = strip.querySelector('[data-t="' + tab + '"]');
    if (focusedTab) focusedTab.focus({ preventScroll: true });
  }
  return result;
}
window.renderVmScreen = renderVmScreen;

                                             
                                    
                                                  
                                       
                                       
function _vmScopeRole() {
  var r = String((window.currentUser && window.currentUser.role) || '').toLowerCase();
  return (r === 'viewer' || r === 'operator') ? r : 'admin';
}
function _vmScopeHasTenant() {
  var t = window.currentUser && window.currentUser.tenant;
  return typeof t === 'string' && t !== '' && t !== '---';
}
function _vmScopeKey() { return _vmScopeRole() + (_vmScopeHasTenant() ? '+t' : ''); }

function vmScopeEmptyState() {
  var role = _vmScopeRole();
  if (role === 'admin') {
    return { title: _L('VM이 없습니다', 'No virtual machines'),
      desc: _L('첫 VM을 만들어 시작하세요. 몇 초 안에 부팅 가능합니다.', 'Create your first VM. Boots in seconds.') };
  }
  var title = _L('볼 수 있는 VM이 없습니다', 'No visible VMs');
  if (_vmScopeHasTenant())
    return { title: title, desc: _L('같은 테넌트의 VM과 직접 만든 VM만 보입니다.', 'Only VMs in your tenant and VMs you created are shown.') };
  if (role === 'viewer')
    return { title: title, desc: _L('이 계정에 tenant가 없어 볼 수 있는 VM이 없습니다', 'This account has no tenant, so no VMs are visible') };
  return { title: title, desc: _L('이 계정에 tenant가 없어 직접 만든 VM만 보입니다', 'This account has no tenant, so only VMs you created are shown') };
}

function vmScopeDashEmptyText() {
  return _vmScopeRole() === 'admin' ? '' : _L('볼 수 있는 VM 없음', 'No visible VMs');
}

function vmScopeActionErrorText(err) {
  if (err && Number(err.code) === -32006 && /only VMs they created/.test(String(err.message || '')))
    return _L('이 VM은 만든 사용자만 조작할 수 있습니다', 'Only the user who created this VM can operate it');
  return (err && err.message) || 'Failed';
}

function vmScopeHealingPendingEmptyText(fallback) {
  return _vmScopeRole() === 'admin' ? fallback
    : _L('대기 항목은 관리자만 볼 수 있습니다', 'Pending items are visible to administrators only');
}
PCV.vmScope = {
  emptyState: vmScopeEmptyState,
  dashEmptyText: vmScopeDashEmptyText,
  actionErrorText: vmScopeActionErrorText,
  healingPendingEmptyText: vmScopeHealingPendingEmptyText,
};

PCV.vm = Object.assign(PCV.vm || {}, {
  listCpu: vmListCpu,
  render: render,
  setSort: setSort,
  getFiltered: getFiltered,
  toggleVmView: toggleVmView,
  renderSummary: renderSummary,
  renderVmScreen: renderVmScreen,
  refreshVmDetail: refreshVmDetail,
  getCheckedVmSubjects: getCheckedVmSubjects,
  replaceVmList: replaceVmList,
  renderNoSelection: _vmRenderNoSelection,
  pinTarget: pinTarget,
  pinnedTarget: pinnedTarget,
  pinnedPeek: pinnedPeek,
  pinnedIdentity: pinnedIdentity,
  pinnedCurrent: pinnedCurrent,
  pinnedOpen: pinnedOpen,
});

                                                                            
window.render = render;
window.setSort = setSort;
window.getFiltered = getFiltered;
window.toggleChk = toggleChk;
window.bulkStop = bulkStop;
window.showCtx = showCtx;
window.renderSummary = renderSummary;
window.toggleVmView = toggleVmView;
window.refreshVmDetail = refreshVmDetail;

})(window.PCV);
