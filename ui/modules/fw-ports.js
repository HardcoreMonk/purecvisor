                                                             
  
                           
                                                                                                
                                                                           
                                                                       
  
                       
                                                 
   
(function (PCV) {
  'use strict';

  function parse(text) {
    if (text === '') return { start: 0, end: 0 };
    var parts = /^(\d{1,5})(?:\s*-\s*(\d{1,5}))?$/.exec(text);
    if (!parts) return null;
    var start = Number(parts[1]);
    var end = parts[2] === undefined ? start : Number(parts[2]);
    return start >= 1 && start <= end && end <= 65535 ? { start: start, end: end } : null;
  }

  window.fwReadPorts = function fwReadPorts(text, messageId) {
    var message = document.getElementById(messageId);
    if (message) PCV.uxlib.clearEl(message);
    var ports = parse(text);
    if (!ports) {
      PCV.uxlib.setMsg(message, 'err', null, window._L(
        '포트는 1–65535의 정수 하나나 시작-끝 범위로 입력하세요. 전 포트는 칸을 비웁니다. 규칙을 추가하지 않았습니다.',
        'Enter one integer 1–65535 or a start-end range; leave the field empty for all ports. No rule was added.'));
    }
    return ports;
  };
})(window.PCV);
