   
              
                                                              
                                                   
  
                                                     
                                                   
   

  
                                                    
  
       
                                         
                                                       
                                                         
  
                       
                                                 
                                                       
                                               
                                                      
                                                              
  
          
                                                                 
                                               
                                                                    
                                                                 
                       
                                                         
                                                            
  
                          
                                             
                                               
                                                       
  
                          
                                                   
                                                         
                                                      
                                                                       
                                                                    
  
               
                           
                                             
                                                                  
                            
                                           
                                                    
  
          
                                       
                                                  
                                                   
                                     
                                                        
                                              
  
                       
                                                   
                                                       
   

                                    
                                             
                                           
if (!window.API_BASE) window.API_BASE = '/api/v1';
if (!window.authToken) window.authToken = sessionStorage.getItem('pcv_token') || '';
if (!window.eventLog) window.eventLog = [];

window.PCV = window.PCV || {};
(function(PCV) {

var _WS_PERIODIC_TYPES = new Set(['metric', 'metrics-update', 'forecast', 'ping']);

var _wsReconnectAttempt = 0;
var _wsMaxReconnect = 5;


var _wsReconnectTimer = null;

                                                          
                                                                 



function _setAuthSurfaceActive(node, active) {
  if (!node) return;
  if (!active && document.activeElement && node.contains(document.activeElement) &&
      typeof document.activeElement.blur === 'function') {
    document.activeElement.blur();
  }
  node.inert = !active;
  if (active) node.removeAttribute('aria-hidden');
  else node.setAttribute('aria-hidden', 'true');
}
function pcvSetLoginVisible(visible) {
  var loginPage = document.getElementById('login-page');
  var app = document.getElementById('app');
  if (loginPage) loginPage.style.display = visible ? 'flex' : 'none';
  _setAuthSurfaceActive(loginPage, !!visible);
  _setAuthSurfaceActive(app, !visible);
  if (document.body) document.body.classList.toggle('login-active', !!visible);
                                                      
                                               
  if (visible && typeof closeMobileSB === 'function') closeMobileSB();
}
window.pcvSetLoginVisible = pcvSetLoginVisible;

                           
var _refreshInProgress = null;

   
var _logoutGeneration = 0;

var _lastLogoutAllGeneration = 0;
                                                             
  
                                                   
                                                         
                                                               
                                                    
                                                                     
                                                        
               
                                                                    
                                                             
                                                 
   
async function _tryRefreshToken() {
  var refreshToken = sessionStorage.getItem('pcv_refresh_token');
  if (!refreshToken) return false;
  if (_refreshInProgress) return _refreshInProgress;
  var generation = _logoutGeneration;
  var pending = (async function() {
    try {
      var r = await fetch(window.API_BASE + '/auth/refresh', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ refresh_token: refreshToken })
      });
      if (!r.ok) return false;
      var d = await r.json();
      if (generation !== _logoutGeneration) {
        if (d && d.refresh_token) _serverLogout(null, d.refresh_token, _lastLogoutAllGeneration > generation);
        return false;
      }
      if (d.access_token) {
        window.authToken = d.access_token;
        sessionStorage.setItem('pcv_token', d.access_token);
        if (d.refresh_token) sessionStorage.setItem('pcv_refresh_token', d.refresh_token);
        return true;
      }
      return false;
    } catch (e) { return false; }
    finally { if (_refreshInProgress === pending) _refreshInProgress = null; }
  })();
  _refreshInProgress = pending;
  return pending;
}

   
                                             
  
                  
                                                                       
                                                         
                                                         
                                   
  
               
                                                      
                                                     
                                        
   

function _redirectToLogin() {
  _logoutGeneration++;
  _refreshInProgress = null;
  _teardownSession();
  pcvSetLoginVisible(true);
  var la = document.getElementById('la');
  if (la) la.classList.remove('hidden');
  var us = document.getElementById('us');
  if (us) { us.classList.add('hidden'); us.style.display = 'none'; }
}

                                                     
                                                  
                                              
var PCV_FETCH_TIMEOUT_MS = 12000;

                                                                  
                                                             
                                                             

function _fetchWithTimeout(url, opts, timeoutMs) {
  var controller = new AbortController();
  var tid = setTimeout(function() { controller.abort(); }, timeoutMs || PCV_FETCH_TIMEOUT_MS);
  var merged = Object.assign({}, opts, { signal: controller.signal });
  return fetch(url, merged).finally(function() { clearTimeout(tid); });
}

   
                                                              
  
                                                                      
                                                            
                                                            
                                                        
                                                          
                               
                                                                             
                                        
   

async function _fetchWithRefresh(url, opts, timeoutMs) {
  var generation = _logoutGeneration;
  var r = await _fetchWithTimeout(url, opts, timeoutMs);

  if (r.status === 401 && generation === _logoutGeneration && sessionStorage.getItem('pcv_refresh_token')) {
    var refreshed = await _tryRefreshToken();
    if (generation !== _logoutGeneration) return r;
    if (refreshed) {
                                                       
      if (opts.headers) {
        if (typeof opts.headers.set === 'function') opts.headers.set('Authorization', 'Bearer ' + window.authToken);
        else opts.headers['Authorization'] = 'Bearer ' + window.authToken;
      }
      return _fetchWithTimeout(url, opts, timeoutMs);
    } else {
      _redirectToLogin();
      throw new Error('Session expired');
    }
  }
  return r;
}

                                                                   
  

                                                             
                                                         
                                                          
                                                                  
                                                                               
                                                       
                                                    
  
               
                                                     
                                                   
                                                         
                                                     
                         
   

                      
             
                                                   
                                                            
                                                     
                                          
  
                                                               
                                        
function fetchGet(u) {
  return _fetchWithRefresh(u, { headers: { Authorization: 'Bearer ' + window.authToken } }).then(r => {
    if (!r.ok) return r.json().catch(() => ({ error: { code: r.status, message: 'HTTP ' + r.status } }));
    return r.json();
  });
}


function fetchPost(u, b, timeoutMs) {
  return _fetchWithRefresh(u, {
    method: 'POST',
    headers: { Authorization: 'Bearer ' + window.authToken, 'Content-Type': 'application/json' },
    body: JSON.stringify(b)
  }, timeoutMs).then(r => {
    if (!r.ok) return r.json().catch(() => ({ error: { code: r.status, message: 'HTTP ' + r.status } }));
    return r.json();
  });
}

function fetchDelete(u, body) {
  var opts = {
    method: 'DELETE',
    headers: { Authorization: 'Bearer ' + window.authToken }
  };
  if (body) { opts.headers['Content-Type'] = 'application/json'; opts.body = JSON.stringify(body); }
  return _fetchWithRefresh(u, opts).then(r => {
    if (!r.ok) return r.json().catch(() => ({ error: { code: r.status, message: 'HTTP ' + r.status } }));
    return r.json();
  });
}

function fetchPut(u, b) {
  return _fetchWithRefresh(u, {
    method: 'PUT',
    headers: { Authorization: 'Bearer ' + window.authToken, 'Content-Type': 'application/json' },
    body: JSON.stringify(b)
  }).then(r => {
    if (!r.ok) return r.json().catch(() => ({ error: { code: r.status, message: 'HTTP ' + r.status } }));
    return r.json();
  });
}

                    
          
                                        
                                                    
                                             
  
                       
                                         
                                                       
                                                  
                                           
                                                                     
   
                                              
  
                  
                                                                    
                                                       
                                                                 
                                                               
                                                          
              
                                                                      
                                        
  
               
                                                            
                                                       
                                                    
                                                       
   
function _onJobFailureEvent(m) {
  var detailEl = document.getElementById('pwr-err-detail');
  if (detailEl) {
    var row = document.createElement('div');
    row.appendChild(document.createTextNode('\u2022 '));
    var methodEl = document.createElement('strong');
    methodEl.textContent = m.method || '?';
    row.appendChild(methodEl);
    row.appendChild(document.createTextNode(': ' + (m.error || 'unknown')));
    detailEl.replaceChildren(row);
  }
  var pfEl = document.getElementById('pwr-p');
  if (pfEl) { pfEl.style.width = '100%'; pfEl.style.background = 'var(--red)'; }
                                                
  var rawMethod = m.method || '?';
  var rawError = m.error || 'unknown';
  var target = '';
  if (m.job_id) {
                                      
    var colonIdx = m.job_id.indexOf(':');
    if (colonIdx > 0) target = m.job_id.substring(colonIdx + 1);
  }
  var title = rawMethod + (target ? ' failed: ' + target : ' failed');
                                                                  
                                        
  if (typeof addNotification === 'function') {
    addNotification('error', title, rawError);
  }
  if (typeof addEvt === 'function') {
    addEvt('FAIL ' + title + ' — ' + rawError);
  }
}





function _onJobPersistenceFailureEvent(m) {
  if (!m || m.result_persisted !== false) return;
  var title = typeof _L === 'function'
    ? _L('작업 결과 저장 실패', 'Job result was not saved') : 'Job result was not saved';
  var detail = (m.method || '?') + ' (' + (m.status || '?') + '), Job ID: ' + (m.job_id || '?') + '. ';
  detail += typeof _L === 'function'
    ? _L('리소스 상태와 감사 로그를 확인하세요.', 'Check the resource state and audit log.')
    : 'Check the resource state and audit log.';
  if (typeof addNotification === 'function') addNotification('warn', title, detail);
  if (typeof addEvt === 'function') addEvt('WARN Job result not saved — ' + detail);
}

   
                                                    
  
                  
                                                              
                                                    
                                    
                                                                
                                                           
                               
                                                           
                                                                      
                                                        
              
                                                         
                                                      
  
               
                                                     
                                                   
                                                 
                                                     
          
   




function _wsScheduleReconnect(delay) {
  if (_wsReconnectTimer) clearTimeout(_wsReconnectTimer);
  _wsReconnectTimer = setTimeout(function() {
    _wsReconnectTimer = null;
    connectWS();
  }, delay);
}

function _wsCancelReconnect() {
  if (_wsReconnectTimer) { clearTimeout(_wsReconnectTimer); _wsReconnectTimer = null; }
}



function _wsCloseIntentionally(ws) {
  if (!ws) return;
  ws._pcvIntentionalClose = true;
  ws.onmessage = null;
  if (window.wsConnection === ws) window.wsConnection = null;
  try { if (typeof ws.close === 'function') ws.close(); } catch (_) {             }
}



function _wsTeardown() {
  _wsCancelReconnect();
  _wsCloseIntentionally(window.wsConnection);
  window.wsConnection = null;
  _wsReconnectAttempt = 0;
  var banner = document.getElementById('ws-reconnect-banner');
  if (banner) banner.remove();
}

function connectWS() {
  _wsCancelReconnect();
  if (!window.authToken) { _wsScheduleReconnect(2e3); return; }
  if (_wsReconnectAttempt >= _wsMaxReconnect) {
    if (!document.getElementById('ws-reconnect-banner')) {
      var banner = document.createElement('div');
      banner.id = 'ws-reconnect-banner';
      banner.style.cssText = 'position:fixed;bottom:40px;right:16px;background:var(--bg2);border:1px solid var(--red);border-radius:6px;padding:10px 16px;z-index:9999;font-size:12px;color:var(--fg)';
                                                                  
                                                           
                                                               
                                                  
                                                   
      var wsFailMsg = (typeof _L === 'function' ? _L('WebSocket 연결 실패', 'WebSocket connection failed') : 'WS failed');
      var wsRetryLabel = (typeof _L === 'function' ? _L('재시도', 'Retry') : 'Retry');
      banner.appendChild(PCV.uxlib.frag(
        PCV.uxlib.el('span', { class: 'color-red' }, '⚠'),
        ' ' + wsFailMsg + ' ',
        PCV.uxlib.el('button', { class: 'btn', style: 'font-size:10px;margin-left:8px', onClick: function() {
          banner.remove();
          _wsReconnectAttempt = 0;
          connectWS();
        } }, wsRetryLabel)
      ));
      document.body.appendChild(banner);
    }
    return;
  }

  if (window.wsConnection) _wsCloseIntentionally(window.wsConnection);
  const p = location.protocol === 'https:' ? 'wss:' : 'ws:';
                                                     
  const ws = new WebSocket(p + '//' + location.host + window.API_BASE + '/ws/events');
  window.wsConnection = ws;
  ws.onopen = () => {
                         
    if (ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify({ type: 'auth', token: window.authToken }));
    }
  };
  ws._pcvAuthDone = false;
  ws.onclose = () => {
    var wasCurrent = window.wsConnection === ws;
    if (wasCurrent) window.wsConnection = null;


    if (ws._pcvIntentionalClose || !wasCurrent) return;
    var wsStatus = document.getElementById('ws-s');
    if (wsStatus) { PCV.uxlib.clearEl(wsStatus); wsStatus.appendChild(PCV.uxlib.el('span', { class: 'color-red' }, '●')); }
    _wsReconnectAttempt++;
    var delay = Math.min(30000, 1000 * Math.pow(2, _wsReconnectAttempt));
    _wsScheduleReconnect(delay);
  };
  ws.onmessage = function(e) {
                              
    if (!ws._pcvAuthDone) {
      try {
        var d = JSON.parse(e.data);
        if (d.type === 'auth_ok') {
          ws._pcvAuthDone = true;
          _wsReconnectAttempt = 0;
          var wsBanner = document.getElementById('ws-reconnect-banner');
          if (wsBanner) wsBanner.remove();
          var wsStatus = document.getElementById('ws-s');
          if (wsStatus) {
            PCV.uxlib.clearEl(wsStatus);
            wsStatus.appendChild(PCV.uxlib.frag(
              PCV.uxlib.el('span', { class: 'neon-blink color-green', style: 'font-size:14px' }, '●'),
              ' ' + (typeof t === 'function' ? t('ws.live') : 'Live')
            ));
          }
          window.addEvt('WS Connected — ' + p + '//' + location.host + ' (real-time events active)');
          return;
        }
        if (d.type === 'auth_fail') {
          if (typeof toast === 'function') toast('WebSocket auth failed', false);
          return;
        }
      } catch (_) {                }
    }
    try {
      const m = JSON.parse(e.data);

      if (_WS_PERIODIC_TYPES.has(m.type)) {
        if (m.type === 'ping' && ws.readyState === WebSocket.OPEN) ws.send('{"type":"pong"}');
        return;
      }
      window.addEvt('WS Event — type: ' + m.type + (m.name ? ', target: ' + m.name : '') + (m.node ? ', node: ' + m.node : ''));
                                                
      if (m.name) {
        var items = document.querySelectorAll('.vi .nm');
        items.forEach(function(el) {
          if (el.textContent === m.name) {
            el.parentElement.style.transition = 'background 0.3s';
            el.parentElement.style.background = 'rgba(0,240,255,0.15)';
            setTimeout(function() { el.parentElement.style.background = ''; }, 2000);
          }
        });
      }
                                                             
                                                                                
      if (m.type === 'job.complete') {
        var jobPayload = m.payload || m;                            
        try { _onJobPersistenceFailureEvent(jobPayload); } catch (_) {}
        if (jobPayload && ['fail', 'failed'].includes(jobPayload.status)) {
          try { _onJobFailureEvent(jobPayload); } catch (_) {}
        }
      }
      if (m.type && (m.type.startsWith('vm-') || m.type.startsWith('vm.'))) {
                                                          
                                                                    
                                                          
                                           
                          
        var doFullRefresh = function(retry) {
          fetchGet(window.API_BASE + '/vms').then(function(r) {


            if (r && r.error) {
              window.vmListError = r.error;
              if (typeof render === 'function') render(true);
              return;
            }
            window.vmListError = null;
            var list = unwrapList(r);
            PCV.vm.replaceVmList(list);
            window.lastLoadTime = Date.now();
            if (typeof render === 'function') render(true);
          }).catch(function() {
                                                      
            if (retry < 2) {
              setTimeout(function() { doFullRefresh(retry + 1); }, 3000 * (retry + 1));
            }
          });
        };
        var eventType = m.type;
        var isStateOnly = (eventType === 'vm.state_changed' || eventType === 'vm-state');
        if (isStateOnly && m.name && window.vmList) {
                                            
          var idx = window.vmList.findIndex(function(v){ return v && v.name === m.name; });
          if (idx >= 0 && m.state) {
            window.vmList[idx].state = m.state;
            if (typeof render === 'function') render(true);
            return;                   
          }
        }
        doFullRefresh(0);
      } else if (m.type === 'network-change') {
        if (window.currentTab === 'networks') window.renderContent();
      } else if (m.type === 'container-change') {
        if (window.currentTab === 'containers') window.renderContent();
      } else if (m.type === 'alert') {
        if (window.currentTab === 'mon-alerts' &&
            PCV.monitor &&
            typeof PCV.monitor.refreshAlertHistoryFromEvent === 'function') {
          PCV.monitor.refreshAlertHistoryFromEvent();
        }
      } else {
        window.loadAll(true);
      }
    } catch (x) {                           }
  };
}

function _loginI18n(key, fallback) {
  var value = (typeof t === 'function') ? t(key) : key;
  return value && value !== key ? value : fallback;
}

async function _readLoginResponse(r) {
  var body = await r.text();
  if (!body) return {};
  try {
    return JSON.parse(body);
  } catch (e) {
      
                                                          
                                           
       
    return {
      error: {
        code: r.status || 0,
        message: _loginI18n('login.bad_response', 'Login server returned an invalid response.')
      }
    };
  }
}

function _loginHttpDetail(status) {
  if (status === 401 || status === 403) {
    return _loginI18n('login.invalid_credentials', 'Invalid username or password.');
  }
  if (status === 429) {
    return _loginI18n('login.too_many', 'Too many login attempts. Try again later.');
  }
  if (status === 502 || status === 503 || status === 504) {
    return _loginI18n('login.service_unavailable', 'Login service is temporarily unavailable.');
  }
  if (status >= 500) {
    return _loginI18n('login.server_error', 'Login server could not process the request.');
  }
  return _loginI18n('login.bad_response', 'Login server returned an invalid response.');
}

function _loginFailureText(status) {
  var titleKey = (status === 401 || status === 403) ? 'login.failed' : 'login.error';
  var titleFallback = (status === 401 || status === 403) ? 'Login failed' : 'Connection error';
  var prefix = _loginI18n(titleKey, titleFallback);
  return prefix + ': ' + _loginHttpDetail(status || 0);
}

function _loginNetworkFailureText(e) {
  var prefix = _loginI18n('login.error', 'Connection error');
  var detail = e && e.name === 'AbortError'
    ? _loginI18n('login.timeout', 'Login request timed out.')
    : _loginI18n('login.network', 'Could not connect to the login server.');
  return prefix + ': ' + detail;
}

                            

                                                  
                                                            
                                                         
                                            
function _finishLogin(user, d) {
  _clearLoginSecret();
  window.authToken = d.access_token;
  sessionStorage.setItem('pcv_token', window.authToken);
  if (d.refresh_token) sessionStorage.setItem('pcv_refresh_token', d.refresh_token);
  sessionStorage.setItem('pcv_user', user);
                                                     
  pcvSetLoginVisible(false);
  document.getElementById('la').classList.add('hidden');
  document.getElementById('us').classList.remove('hidden');
  document.getElementById('us').style.display = 'flex';
  document.getElementById('us-name').textContent = user;
  if (typeof window.__pcvDismissSplash === 'function') window.__pcvDismissSplash();
  window.toast(typeof t === 'function' ? t('logged.in') + ': ' + user : 'Logged in: ' + user);
  window.addEvt('AUTH Login successful — user: ' + user + ', JWT issued');
  window.loadAll();
  connectWS();
  startSessionWatch();
                                       
  if (typeof pcvPostLoginInit === 'function') pcvPostLoginInit();
}

                                                                       
                                                                    
                                                                
                                                           
   
                                               
  
                  
                                                               
                                                          
                                                                   
                                      
                                                                          
                                                   
                   
  
               
                                                            
                                                               
                                  
   
var _loginPageInFlight = false;
function _setLoginPageBusy(busy) {
  var button = document.querySelector('#login-cred-actions .login-submit[type="submit"]');
  if (!button) return;
  button.disabled = !!busy;
  button.setAttribute('aria-busy', busy ? 'true' : 'false');
  var label = button.querySelector('.login-submit-label');
  if (label) {
    label.textContent = busy
      ? _loginI18n('login.loading', 'Signing in…')
      : _loginI18n('login', 'Login');
  }
}

async function doLoginPage() {
  const user = document.getElementById('login-user')?.value.trim();
  const pass = document.getElementById('login-pass')?.value;
  const errEl = document.getElementById('login-err');
  if (errEl) errEl.textContent = '';
  if (!user || !pass) { if (errEl) errEl.textContent = typeof t === 'function' ? t('login.required') : 'Required'; return; }
                                                             
                                                      
                                                             
  if (_loginPageInFlight) return;
  _loginPageInFlight = true;
  _setLoginPageBusy(true);
  try {
    const r = await _fetchWithTimeout(window.API_BASE + '/auth/token', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ username: user, password: pass })
    });
    const d = await _readLoginResponse(r);
                                                             
                                                 
                                                                     
                                              
    if (r.ok && d.totp_required) { _totpBeginVerify(user, d.pending_token); return; }
    if (r.ok && d.totp_enroll_required) {
      if (window.PCV && PCV.totp && typeof PCV.totp.beginForcedEnroll === 'function') {
        PCV.totp.beginForcedEnroll(user, d.pending_token, _finishLogin);
      } else if (errEl) {
        errEl.textContent = _loginI18n('login.totp.title', 'TOTP verification');
      }
      return;
    }
    if (r.ok && d.access_token) {
      _finishLogin(user, d);
    } else {
      if (errEl) errEl.textContent = _loginFailureText(r.status);
    }
  } catch (e) {
    if (errEl) errEl.textContent = _loginNetworkFailureText(e);
  } finally {
    _loginPageInFlight = false;
    _setLoginPageBusy(false);
  }
}

                                
                                                   
                                              
                                                              
                                                                  
                                                            
var _totpLoginCtx = null;

                                                 
                                                       
function _setLoginTotpMode(on) {
  var fields = document.getElementById('login-cred-fields');
  var actions = document.getElementById('login-cred-actions');
  var step = document.getElementById('login-totp-step');
  if (fields) fields.hidden = !!on;
  if (actions) actions.hidden = !!on;
  if (step) step.hidden = !on;
}

function _totpResetLoginStep() {
  _totpLoginCtx = null;
  var codeInput = document.getElementById('login-totp-code');
  if (codeInput) codeInput.value = '';
  _setLoginTotpMode(false);
}

function _totpBeginVerify(user, pendingToken) {
  _totpLoginCtx = { user: user, pendingToken: pendingToken };
  var errEl = document.getElementById('login-err');
  if (errEl) errEl.textContent = '';
  _setLoginTotpMode(true);
  var codeInput = document.getElementById('login-totp-code');
  if (codeInput) { codeInput.value = ''; try { codeInput.focus(); } catch (e) {                } }
}

                                        
                                                                             
function _totpFailureText(status, d) {
  var code = d && d.error && d.error.code;
  if (status === 401 && code === 'TOTP_PENDING_EXPIRED') return _loginI18n('login.totp.expired', 'Expired — please log in again');
  if (status === 429 || code === 'TOTP_LOCKED') return _loginI18n('login.totp.locked', 'Too many attempts');
  return _loginI18n('login.totp.invalid', 'Invalid code');
}

async function _totpSubmitLogin() {
  if (!_totpLoginCtx) return;
  var errEl = document.getElementById('login-err');
  if (errEl) errEl.textContent = '';
  var codeInput = document.getElementById('login-totp-code');
  var code = codeInput ? codeInput.value.trim() : '';
  if (!code) { if (errEl) errEl.textContent = _loginI18n('login.required', 'Required'); return; }
  var ctx = _totpLoginCtx;
  try {
    const r = await _fetchWithTimeout(EP.AUTH_TOTP_VERIFY(), {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ pending_token: ctx.pendingToken, code: code })
    });
    const d = await _readLoginResponse(r);
    if (r.ok && d.access_token) {
      _totpResetLoginStep();
                                                           
      if (d.recovery_codes && window.PCV && PCV.totp && typeof PCV.totp.showRecoveryCodes === 'function') {
        PCV.totp.showRecoveryCodes(d.recovery_codes);
      }
      _finishLogin(ctx.user, d);
    } else {
      if (errEl) errEl.textContent = _totpFailureText(r.status, d);
                                                    
      if (r.status === 401 && d && d.error && d.error.code === 'TOTP_PENDING_EXPIRED') _totpResetLoginStep();
    }
  } catch (e) {
    if (errEl) errEl.textContent = _loginNetworkFailureText(e);
  }
}

                                                        
                                                                 
function _totpToggleRecovery() {
  var codeInput = document.getElementById('login-totp-code');
  var label = document.getElementById('login-totp-label');
  var link = document.getElementById('login-totp-recovery-link');
  if (!codeInput) return;
  var recovery = codeInput.getAttribute('data-recovery') !== '1';
  codeInput.setAttribute('data-recovery', recovery ? '1' : '0');
  codeInput.setAttribute('inputmode', recovery ? 'text' : 'numeric');
  codeInput.setAttribute('placeholder', recovery ? 'xxxxx-xxxxx' : '000000');
  if (label) label.textContent = recovery ? _loginI18n('login.totp.recovery_link', 'Use recovery code') : _loginI18n('login.totp.prompt', 'Enter the 6-digit code');
  if (link) link.textContent = recovery ? _loginI18n('login.totp.prompt', 'Enter the 6-digit code') : _loginI18n('login.totp.recovery_link', 'Use recovery code');
  try { codeInput.focus(); } catch (e) {                }
}

                                                          
                                                       
async function doLogin() {
  const user = document.getElementById('iu')?.value.trim();
  const pass = document.getElementById('ip')?.value;
  try {
    const r = await _fetchWithTimeout(window.API_BASE + '/auth/token', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ username: user, password: pass })
    });
    const d = await _readLoginResponse(r);
    if (r.ok && d.access_token) {
      window.authToken = d.access_token;
      sessionStorage.setItem('pcv_token', window.authToken);
      if (d.refresh_token) sessionStorage.setItem('pcv_refresh_token', d.refresh_token);
      sessionStorage.setItem('pcv_user', user);
                                                         
      document.getElementById('la').classList.add('hidden');
      document.getElementById('us').classList.remove('hidden');
      document.getElementById('us').style.display = 'flex';
      document.getElementById('us-name').textContent = user;
      if (typeof window.__pcvDismissSplash === 'function') window.__pcvDismissSplash();
      window.toast(typeof t === 'function' ? t('logged.in') + ': ' + user : 'Logged in: ' + user);
      window.addEvt('AUTH Login successful — user: ' + user);
      window.loadAll();
      connectWS();
      startSessionWatch();
    } else {
      window.toast(_loginFailureText(r.status), false);
    }
  } catch (e) {
    window.toast(_loginNetworkFailureText(e), false);
  }
}

   
                                
  
                  
                                                           
                                                                           
                                                          
                                                        
function _clearLoginSecret() {
  var pass = document.getElementById('login-pass');
  if (pass) { pass.value = ''; pass.type = 'password'; }
  var icon = document.querySelector('.login-pass-toggle use');
  if (icon) icon.setAttribute('href', '#pcv-i-eye');
}


function _clearSessionRecords() {
  if (typeof window.clearNotifications === 'function') window.clearNotifications();
  if (typeof window.clearEvts === 'function') window.clearEvts();
  var panel = document.getElementById('panel-events');
  if (panel) panel.textContent = '';
  _resetShellCache();
}

function _resetShellCache() {
  if (window._shellSlow) window._shellSlow = { ctrs: null, alerts: null, sec: null, storage: null, healing: null, raw: {} };
  if (window._dashVms) window._dashVms = [];
  if (PCV.shell && PCV.shell.update) {
    PCV.shell.update({ vms: null, ctrs: null, alerts: null, sec: null, storage: null, healing: null });
  }
}

function _teardownSession() {
  _clearLoginSecret();
  window.authToken = '';
  sessionStorage.removeItem('pcv_token');
  sessionStorage.removeItem('pcv_refresh_token');
  sessionStorage.removeItem('pcv_user');
  _wsTeardown();
  window.currentUser = null;
  _clearSessionRecords();
  if (PCV.modalCore && typeof PCV.modalCore.close === 'function') PCV.modalCore.close(true);
}

async function _serverLogout(accessToken, refreshToken, all) {
  if (!accessToken && !refreshToken) return false;
  var headers = { 'Content-Type': 'application/json' };
  if (accessToken) headers.Authorization = 'Bearer ' + accessToken;
  var opts = { method: 'POST', headers: headers, keepalive: true };
  if (refreshToken) opts.body = JSON.stringify({ refresh_token: refreshToken });
  try {
    var r = await _fetchWithTimeout(all ? EP.AUTH_LOGOUT_ALL() : EP.AUTH_LOGOUT(), opts);
    return !!(r && r.ok);
  } catch (e) {
    return false;
  }
}

function _finishLocalLogout(message, all) {
  _logoutGeneration++;
  if (all) _lastLogoutAllGeneration = _logoutGeneration;
  _refreshInProgress = null;
  _teardownSession();
  window.vmList = [];
  window.vmListError = null;
  pcvSetLoginVisible(true);
  document.getElementById('la').classList.remove('hidden');
  document.getElementById('us').classList.add('hidden');
  document.getElementById('us').style.display = 'none';
  PCV.uxlib.clearEl(document.getElementById('ws-s'));
  PCV.uxlib.clearEl(document.getElementById('vl'));
  PCV.uxlib.clearEl(document.getElementById('cb'));
  PCV.ui._renderTarget = null;
  var _vcEl = document.getElementById('vc');
  if (_vcEl) _vcEl.textContent = '0';
  window.toast(message);
  window.addEvt(message);
}













  
               
function doLogout() {
  var serverLogout = _serverLogout(window.authToken, sessionStorage.getItem('pcv_refresh_token'), false);
  _finishLocalLogout(typeof t === 'function' ? t('logged.out') : 'Logged out');
  return serverLogout;
}
                                                    
                                           
   
async function doLogoutAll() {
  var tr = typeof t === 'function' ? t : function(k) { return k; };
  var confirmed = await window.customConfirm(tr('logout.all.confirm.title'), tr('logout.all.confirm.body'));
  if (!confirmed) return false;
  var serverLogout = _serverLogout(window.authToken, sessionStorage.getItem('pcv_refresh_token'), true);
  _finishLocalLogout(tr('logged.out.all'), true);
  return serverLogout;
}

                                    
var _sessionCheckInterval = null;
   
                                                               
  
                  
                                                           
                                                      
                                          
                                                                      
                                                             
                                                      
                                                        
                            
  
               
                                                      
                                                    
                               
   
function startSessionWatch() {
  if (_sessionCheckInterval) clearInterval(_sessionCheckInterval);
  _sessionCheckInterval = setInterval(function() {
    var token = window.authToken;
    if (!token) return;
    try {
      var payload = JSON.parse(atob(token.split('.')[1]));
      var exp = payload.exp * 1000;
      var remaining = exp - Date.now();
      if (remaining < 0) {
                     
        clearInterval(_sessionCheckInterval);
        _redirectToLogin();
        toast(typeof _L === 'function' ? _L('세션 만료 — 다시 로그인하세요', 'Session expired — please login again') : 'Session expired', false);
      } else if (remaining < 300000) {
                                         
        var mins = Math.ceil(remaining / 60000);
        var el = document.getElementById('session-warn');
        if (!el) {
          el = document.createElement('div');
          el.id = 'session-warn';
          el.style.cssText = 'position:fixed;bottom:40px;left:50%;transform:translateX(-50%);background:var(--bg2);border:1px solid var(--yellow);border-radius:6px;padding:8px 16px;z-index:9999;font-size:12px;color:var(--fg)';
          document.body.appendChild(el);
        }
        var lblExpires = typeof _L === 'function' ? _L('세션 만료까지', 'Session expires in') : 'Expires in';
        var lblMin = typeof _L === 'function' ? _L('분', 'min') : 'min';
        PCV.uxlib.clearEl(el);
        el.appendChild(PCV.uxlib.frag(
          PCV.uxlib.el('span', { class: 'color-yellow' }, '⚠'),
          ' ' + lblExpires + ' ' + mins + lblMin
        ));
                                                                   
        if (remaining < 120000) {
          _tryRefreshToken().then(function(ok) {
            if (ok) {
              var warn = document.getElementById('session-warn');
              if (warn) warn.remove();
              toast(typeof _L === 'function' ? _L('세션 자동 갱신됨', 'Session auto-renewed') : 'Session renewed');
            }
          }).catch(function(){});
        }
      } else {
        var warn = document.getElementById('session-warn');
        if (warn) warn.remove();
      }
    } catch (e) {                   }
  }, 30000);
}

                             
                                                                   
                                                        
                                                   
                             
function restoreSession() {
  if (!window.authToken) {
                            
    pcvSetLoginVisible(true);
    var la = document.getElementById('la');
    if (la) la.classList.remove('hidden');
    return;
  }
  const savedUser = sessionStorage.getItem('pcv_user') || 'admin';
                                           
  var refreshToken = sessionStorage.getItem('pcv_refresh_token');
  (refreshToken ? _tryRefreshToken().then(function(ok) {
    if (!ok) throw new Error('refresh failed');
    return true;
  }) : fetchGet(window.API_BASE + '/vms')).then(() => {
    pcvSetLoginVisible(false);
    document.getElementById('la').classList.add('hidden');
    const us = document.getElementById('us');
    if (us) { us.classList.remove('hidden'); us.style.display = 'flex'; }
    document.getElementById('us-name').textContent = savedUser;
    if (typeof window.__pcvDismissSplash === 'function') window.__pcvDismissSplash();
    window.loadAll();
    connectWS();
    startSessionWatch();
                                                              
                                                         
                                                               
                                                         
    if (typeof pcvPostLoginInit === 'function') pcvPostLoginInit();
  }).catch(() => {
    sessionStorage.removeItem('pcv_token');
    sessionStorage.removeItem('pcv_user');
                                         
    window.authToken = '';
  });
}

                                  
var _apiActivityLog = [];

                                     
var _perfMetrics = {
  pageLoadTime: 0,
  firstContentfulPaint: 0,
  apiCallCount: 0,
  apiTotalTime: 0,
  avgApiTime: 0
};

                              
window.addEventListener('load', function() {
  setTimeout(function() {
    if (window.performance && window.performance.timing) {
      var t = window.performance.timing;
      _perfMetrics.pageLoadTime = t.loadEventEnd - t.navigationStart;
    }
    if (window.performance && window.performance.getEntriesByType) {
      var paints = window.performance.getEntriesByType('paint');
      paints.forEach(function(p) {
        if (p.name === 'first-contentful-paint') _perfMetrics.firstContentfulPaint = Math.round(p.startTime);
      });
    }
  }, 100);
});

                                     

   
                                   
  
                                             
                                                      
  
                               
                        
   
function unwrapData(r) {
  if (r == null) return r;
  if (r.data !== undefined) return r.data;
  if (r.result !== undefined) return r.result;
  return r;
}

   
                                   
  
                              
  
                               
                                     
   
function unwrapList(r) {
  if (Array.isArray(r)) return r;
  var d = unwrapData(r);
  return Array.isArray(d) ? d : [];
}




function jobFailureReason(job) {
  job = job || {};
  var candidates = [job.result, job.detail, job.status];
  for (var i = 0; i < candidates.length; i++) {
    var value = candidates[i];
    if (value === undefined || value === null) continue;
    var parsed = value;
    if (typeof value === 'string') {
      if (!value.trim()) continue;
      try { parsed = JSON.parse(value); } catch (_) { return value; }
    }
    if (parsed && typeof parsed === 'object') {
      var keys = ['error', 'message'];
      for (var k = 0; k < keys.length; k++) {
        var m = parsed[keys[k]];
        if (typeof m === 'string' && m.trim()) return m;
      }
      continue;
    }
    if (typeof parsed === 'string') { if (parsed.trim()) return parsed; continue; }
    if (typeof parsed === 'number' && isFinite(parsed)) return String(parsed);
  }
  return 'Job ' + (job.status || 'failed');
}

async function waitForJob(jobId, options) {
  var attempts = options && options.attempts || 5;
  var interval = options && options.interval !== undefined ? options.interval : 2000;
  var job = { job_id: jobId, status: 'pending' };
  for (var i = 0; i < attempts; i++) {
    if (i) await new Promise(resolve => setTimeout(resolve, interval));
    var response = await fetchGet(EP.JOB(jobId));
    if (response && response.error) throw new Error(response.error.message || 'Unable to read job result');
    job = unwrapData(response) || job;
    if (['failed', 'cancelled', 'interrupted'].includes(job.status))
      throw new Error(jobFailureReason(job));
    if (job.status === 'completed') return job;
  }
  return job;
}

                                                 
                                       
                                      
                                                        
                                                    
var _pollingTimers = {};
                                                      
                                                                
                                                            
                                                           
                                                                   
function startAdaptivePolling(id, fn, intervalMs, skipImmediate) {
  stopAdaptivePolling(id);
  var run = function() {
    if (document.hidden) return;                  
    fn();
  };
  if (!skipImmediate) run();
  _pollingTimers[id] = setInterval(run, intervalMs);
                                                                
  var _vc = function() {
    if (!_pollingTimers[id]) { document.removeEventListener('visibilitychange', _vc); return; }
    if (!document.hidden) run();
  };
  if (!window._pollingListeners) window._pollingListeners = {};
  window._pollingListeners[id] = _vc;
  document.addEventListener('visibilitychange', _vc);
}
function stopAdaptivePolling(id) {
  if (_pollingTimers[id]) { clearInterval(_pollingTimers[id]); delete _pollingTimers[id]; }
  if (window._pollingListeners && window._pollingListeners[id]) {
    document.removeEventListener('visibilitychange', window._pollingListeners[id]);
    delete window._pollingListeners[id];
  }
}

                                                    
                                                                    
                                             
                                                        
                                                 
                                                               
                                               
var _origFetch = window.fetch;
window.fetch = function() {
  var url = arguments[0] || '';
  if (typeof url === 'string' && url.includes('/api/')) {
    _perfMetrics.apiCallCount++;
    var start = performance.now();
    return _origFetch.apply(this, arguments).then(function(r) {
      _perfMetrics.apiTotalTime += (performance.now() - start);
      _perfMetrics.avgApiTime = Math.round(_perfMetrics.apiTotalTime / _perfMetrics.apiCallCount);
      return r;
    });
  }
  return _origFetch.apply(this, arguments);
};

                                             
                                      
                                                 
                          
PCV.api = {
  RPC_ERROR: Object.freeze({
    CONFLICT: -32002,
    TOTP_REQUIRED: -32007,
    TOTP_ENROLL_REQUIRED: -32008,
    TOTP_INVALID_CODE: -32009,
    TOTP_PENDING_EXPIRED: -32010,
    TOTP_LOCKED: -32011
  }),
  fetchGet: fetchGet,
  fetchPost: fetchPost,
  fetchDelete: fetchDelete,
  fetchPut: fetchPut,
                                                                  
                                           
  _fetchWithTimeout: _fetchWithTimeout,
  unwrapData: unwrapData,
  unwrapList: unwrapList,
  waitForJob: waitForJob,
  jobFailureReason: jobFailureReason,
  connectWS: connectWS,
  doLoginPage: doLoginPage,
  doLogin: doLogin,
  doLogout: doLogout,
  doLogoutAll: doLogoutAll,
  restoreSession: restoreSession,
  startSessionWatch: startSessionWatch,
  startAdaptivePolling: startAdaptivePolling,
  stopAdaptivePolling: stopAdaptivePolling,
  _tryRefreshToken: _tryRefreshToken,
  _redirectToLogin: _redirectToLogin,
  _apiActivityLog: _apiActivityLog,
  _perfMetrics: _perfMetrics
};

                                                                         
                                                               
                                   
                                      
                                            
                                                      
window.unwrapData = unwrapData;
window.unwrapList = unwrapList;
window.fetchGet = fetchGet;
window.fetchPost = fetchPost;
window.fetchDelete = fetchDelete;
window.fetchPut = fetchPut;
window._tryRefreshToken = _tryRefreshToken;
window._redirectToLogin = _redirectToLogin;
window.connectWS = connectWS;
window.doLoginPage = doLoginPage;
window.doLogin = doLogin;
window.doLogout = doLogout;
window.doLogoutAll = doLogoutAll;
                                                                          
window.doLoginTotpSubmit = _totpSubmitLogin;
window.doLoginTotpRecoveryToggle = _totpToggleRecovery;
window.startSessionWatch = startSessionWatch;
window.restoreSession = restoreSession;
window.startAdaptivePolling = startAdaptivePolling;
window.stopAdaptivePolling = stopAdaptivePolling;
window._apiActivityLog = _apiActivityLog;
window._perfMetrics = _perfMetrics;
                                                                
                                             

})(window.PCV);
