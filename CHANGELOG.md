# Changelog

## 2.2.3 안정화 릴리스 — 2026-12-13

2.2.2 이후 공개 main에 더했던 시정을 릴리스 자산(`.deb`·BPF)에 담은 릴리스다. 새 RPC 메서드·설정 키·DB는 없다. 2.2.2
설치본과 비교하면 **전에는 성공하던 호출 일부를 이제 거절하거나 돌려주는 내용이 바뀐다** — 아래 **비호환** 표시 항목을
업그레이드 전에 확인한다.

### 업그레이드 시 확인할 점

- **`network.ovs.delete`.** DPDK 표지가 있는 빈 OVS 브리지만 지운다. 이 호출로 다른 OVS 브리지를 지우던 절차는 바꾼다.
- **컨테이너 읽기(비ADMIN).** VM 읽기와 같은 범위(자기 것 + 같은 테넌트)만 보인다. ADMIN이 아닌 계정으로 전체 목록을 읽는
  대시보드·스크립트는 결과가 줄어든다.
- **원격 복제.** 원격에 같은 이름의 데이터셋이 있거나 복제 뒤 원격에서 쓰기가 있었으면 복제가 실패한다.
- **격리(tenant-overlay) VM의 자동 시작.** 켜기 요청은 거절된다. 이미 켜 둔 VM은 `vm.autostart enable:false`로 끈다.
- **OVN.** OVS 전역 키가 쓰려는 값과 다르면 OVN 로컬 준비를 건너뛴다. 호스트 주소나 `[ovn]` 설정을 바꾼 적이 있으면 로그를
  확인한다.
- `.deb` 설치만으로는 실행 중인 데몬이 다시 시작되지 않는다. 설치 뒤 `sudo systemctl restart purecvisorsd`를 한다.
- 2.2.1 이하에서 올리면 아래 2.2.2 항목의 "업그레이드 시 확인할 점"(전용 업링크의 NetworkManager, Local VPC 필터)도 따른다.

### `network.ovs.delete`는 DPDK 표지가 있는 빈 OVS 브리지만 지운다
- **비호환:** 전에는 이름만 맞으면 어떤 OVS 브리지든 포트째 지웠다(`br-int`, 호스트에서 직접 만든 것 포함). 이제 `dpdk.bridge.create` 브리지(`purecvisor-owner=dpdk-bridge`) 가운데 **포트가 없는 것**만 지운다. 그 밖은 `-32000`으로 거절하고 아무것도 바꾸지 않는다.
- overlay 브리지는 비어 있어도 거절한다 — `overlay.delete`를 쓴다. `network.ovs.create`로 만든 브리지와 VLAN fake 브리지도 표지가 없어 거절한다. 호스트에서 `ovs-vsctl del-br <bridge>`로 지운다.
- 소유·목록·포트 조회에 실패하면 지우지 않는다. 삭제는 표지를 다시 확인하는 한 OVSDB 트랜잭션이다. 없는 이름은 전처럼 성공한다. `-`로 시작하는 이름은 `-32602`다.
- 알려진 한계: 포트 확인과 삭제 사이에 붙는 포트는 막지 못한다.

### 컨테이너 읽기를 비ADMIN에게 소유·테넌트 범위로 줄인다
- `container.list`·`container.metrics`·`container.nic.list`·`container.snapshot.list`·`container.volume.list`·`container.health.get`이 모든 컨테이너를 VIEWER 이상에게 보여 주던 것을, VM 읽기와 같은 술어로 **자기가 만든 컨테이너 + 같은 테넌트 컨테이너**로 좁혔다(테넌트가 없으면 자기 것만, 소유 표지가 없는 컨테이너는 관리자만). ADMIN·UDS 응답은 그대로다.
- **비호환(비ADMIN만):** ① `container.list`는 보이는 행만(건수·`offset`·`limit`은 거른 뒤 기준) ② 남의·없는 컨테이너 단일 읽기는 −32006 한 문구(`container.nic.list`가 없는 이름에 주던 빈 배열도 −32006) ③ `container.volume.list`에서 `host_path` 필드 제거(ADMIN만 유지) ④ 이름 없는 `container.health.get`(전체 목록)은 −32006이고, 그 밖 읽기의 `name` 없음·형식 위반은 −32602 대신 −32006이다.
- 컨테이너 이름이 실리는 다른 통로도 줄였다(비ADMIN만): 컨테이너 작업 완료 WebSocket 이벤트는 행위자 범위(내가 또는 같은 테넌트 사용자가 실행한 작업)만 받는다(관리자가 내 컨테이너에 한 작업의 이벤트는 오지 않는다). `/metrics`의 컨테이너 줄과 `monitor.processes`의 컨테이너 행은 보이는 컨테이너만 남는다.
- 알려진 한계: 보이지 않는 이름을 반복해 묻는 비ADMIN 클라이언트는 호출마다 `denied` 감사 1행을 남긴다.

### 원격 복제 수신이 기존 데이터셋을 덮어쓰지 않는다
- `backup.replicate`가 원격에서 실행하는 `sudo zfs recv`에서 강제 플래그 `-F`를 뺐다(전체·증분 모두). 원격 명령 줄이 `-F` 하나 짧아진다.
- **비호환:** ① 원격에 같은 이름의 기존 데이터셋이 있으면 전체 수신은 `destination ... exists`로 거절돼 복제가 실패한다(전에는 스냅숏 없는 같은 이름 데이터셋을 덮어썼다) ② 복제 뒤 원격에서 쓰기가 있었으면 증분 수신이 `has been modified since most recent snapshot`으로 실패한다(전에는 그 쓰기를 말없이 버렸다). 실패는 작업 실패로 올라온다(`jobs.get`의 `error`). 운영자 조치: 원격 복제본을 확인해 쓰기를 버려도 되면 원격에서 `zfs rollback <데이터셋>@<마지막 복제 스냅숏>`, 아니면 데이터셋을 `zfs rename`으로 옮기거나 지운 뒤 전체 재복제.
- 알려진 한계: 원격 sudoers가 수신 명령 줄을 고정해 두었으면 `-F` 없는 줄이 거절될 수 있다(원격 설정 확인).

### OVN 로컬 준비가 OVS 전역 키를 덮어쓰지 않는다
- OVN을 쓸 수 있는 호스트에서 데몬은 기동마다 `ovn-remote`·`system-id`·`ovn-encap-type`·`ovn-encap-ip`를 조건 없이 쓰고 `ovn-controller`를 재시작했다. 이제 키마다 지금 값을 읽어 없으면 쓰고, 같으면 쓰지 않고, 다르면 거부한다. 키를 하나라도 실제로 썼을 때만 `ovn-controller`를 재시작하고(로그 수준 낮추기도 그때만), 넷이 모두 같은 기동은 재시작이 없다. `scripts/install-ovn-single.sh`도 같은 규칙을 따른다.
- **동작이 달라지는 곳:** 키 하나라도 쓰려는 값과 다르면 아무 키도 쓰지 않고 OVN 로컬 준비만 건너뛴다(데몬은 뜬다). 로그에 어느 키가 왜 다른지 한 줄이 남는다. 호스트 주소나 `[ovn]` 설정을 바꾼 뒤에는 운영자가 옛 키 값을 직접 고쳐야 한다(가이드 로그 절 참조).
- 로그 수준 안전장치(`file:err`)는 이제 키를 쓴 기동에서만 걸린다. 네 키가 이미 같은 평소 기동에서는 걸리지 않으므로 `ovn-controller`가 다시 뜨면 배포판 기본 수준으로 돌아간다. 계속 낮춰 두려면 호스트의 `ovn-ctl` 로그 옵션을 쓴다(가이드 참조).
- 알려진 한계: 제품은 자기가 쓴 값과 운영자가 둔 값을 구분하지 못한다. 쓰기는 키를 하나씩 쓰므로 중간 실패 때 일부만 쓰일 수 있다(다음 기동이 나머지를 쓴다).

### 격리(tenant-overlay) VM은 자동 시작을 켤 수 없고, 재부팅 뒤 회선 없이 떠 있으면 부팅 때 정지된다
- 호환성이 바뀐다: `vm.autostart`로 tenant-overlay VM의 자동 시작을 **켜는** 요청(`enable:true`)과, 메타데이터를 읽을 수 없는 VM의 자동 시작을 **켜는** 요청은 `-32002`로 거절된다. 이미 켜진 자동 시작을 끄는 요청(`enable:false`)과 조회는 그대로다.
- 이유: libvirt 자동 시작은 `vm.start`의 오버레이 배선을 지나지 않아, 재부팅 뒤 tap이 전용 회선 없이 root 네트워크에 남고 부팅 복구가 데몬을 종료시켜 재시작이 반복될 수 있었다.
- 부팅 때 실행 중인 VM 가운데 tenant-overlay 메타데이터가 있고 전용 회선이 없고 tap이 root 네트워크에 있는 VM을 정지한다. 회선 목록을 읽지 못하면 아무것도 정지·회수하지 않는다.
- `vm.autostart`는 메인 루프 밖 실행 레인에서 돈다. 과부하 때 조회를 포함해 `-32004` 또는 종료 중 `-32000`을 받을 수 있다.
- 알려진 한계: 이미 자동 시작이 켜진 오버레이 VM은 운영자가 `vm.autostart enable:false`로 끄거나 `virsh autostart --disable`로 꺼야 한다(부팅 정지는 마지막 방어선이다).

### `vm.delete`의 마지막 `zfs destroy`에 busy 시 기존 정착 재시도를 적용한다
- 실행 중인 VM 둘을 동시에 삭제하면 가끔 `zfs destroy`가 `dataset is busy`로 실패했다. 이제 생성·가져오기 실패 정리가 쓰는 재시도 창구(busy일 때만 0.2·0.4·0.8·1.6초 간격 최대 4번)를 지난다. 삭제마다 `udevadm settle`이 한 번 더 돌고(보통 즉시, 최악 5초), busy일 때만 최대 3.0초 더 걸린다.
- 실패 사유 문구는 `zfs: ` 접두가 붙는다. 알려진 한계: busy가 3초를 넘기면 전과 같이 실패하고 정의는 롤백된다. 되돌아온 VM은 디스크 앞부분이 지워진 상태라 게스트가 부팅하지 못한다. 켜지 말고 다시 삭제한다.

### `pcvctl <명령> --help`가 이름 `--help`의 변경 요청으로 나가지 않는다
- 이름 자리의 정확한 `--help`·`-h`는 종료 코드 2로 끝나고 아무것도 보내지 않는다(`pcvctl <object> --help`로 안내). `vm create`는 `--help`·`-h`가 어느 자리에 있어도 사용법만 출력한다. 그 밖의 `-`로 시작하는 이름(`-x`, `-old`)은 전처럼 보낸다.
- 알려진 한계: 이름이 정확히 `--help`·`-h`인 객체는 이 자리에서 CLI로 다룰 수 없다. REST·UI로 다룬다.

### 형식이 어긋난 요청이 디스패처에서 데몬 로그에 CRIT를 남기지 않는다
- `"params": []`처럼 객체가 아닌 값을 보내면 디스패처가 json-glib critical 한 줄을 남겼다. 이제 조용히 "params 없음"으로 읽는다. `method`가 없거나 객체·배열일 때, `params.name`·`params.vm_id`가 객체·배열일 때도 같다. 응답과 오류 코드는 전과 같다.

## 2.2.2 안정화 릴리스 — 2026-12-09

2.2.1 이후의 Single Edge 변경을 담은 릴리스다. 2.2.1 뒤 공개 main에만 있던 변경(바로 아래 "2026-11-18 2.2.1 이후
main 변경" — VM 구성 변경 이력과 그 DB `vm_config_history.db`, DPDK VM 단위 PMD 정렬, `vm_uuid` 라벨 등)이 이 릴리스에
처음 들어가고, 그 위에 아래의 보안·데이터 보호·안정성 시정을 담는다. 아래 시정은 새 RPC 메서드·설정 키·DB를 더하지
않는다. 대신 **전에는 성공하던 호출 일부를 이제 거절한다**(남의 객체를 지우거나 덮어쓰던 호출, 잘못 읽히던 입력).
업그레이드 전에 아래 "업그레이드 시 확인할 점"을 확인한다.

### 업그레이드 시 확인할 점

- **2.2.1 뒤 main 변경의 영향.** VM 계열 Prometheus 지표에 `vm_uuid` 라벨이 붙어 새 시계열이 시작하고,
  `purecvisor_healing_policy_triggered_total`은 모드와 무관하게 발동 수를 센다. `pcvctl vm memory-stats`는 없는 게스트 값을
  `0` 대신 `-`로 찍는다. VM 구성 변경 이력은 기본으로 켜져 `vm_config_history.db`를 만든다(`[vm_config_history]`). DPDK VM은
  정지 → 시작 때 PMD 정렬을 건다(`[dpdk] vhost_pmd_affinity`, 기본 `auto`). 자세한 내용은 아래 절을 본다.
- **전용 업링크(`bridge/dedicated`)와 NetworkManager.** 제품은 NetworkManager 설정을 쓰지 않고 상태만 읽으며,
  NetworkManager가 관리하는 NIC나 상태를 읽지 못한 NIC는 거부한다. NetworkManager가 관리하는 NIC의 **기존 전용 브리지는
  업그레이드 뒤 첫 재부팅에서 복원이 거부되고 그 브리지의 게스트가 망을 잃는다.** 올리기 전에 전용 브리지와 NIC를 나열하고
  (`sudo find /var/lib/purecvisor/networks -name '*.json' -exec grep -HoE '"(uplink_mode|physical_if)":"[^"]*"' {} +`),
  관리 중인 NIC는 가이드 "전용 업링크와 NetworkManager"의 운영자 절차로 관리 밖에 둔다. `.deb` 설치만으로는 데몬이 다시
  시작되지 않으므로 설치 뒤 `sudo systemctl restart purecvisorsd`를 하고, 다음 재부팅 전에
  `sudo journalctl -u purecvisorsd -b | grep 'physical bridge reconcile'`로 경고 줄을 확인한다.
- **Local VPC(Linux backend).** VPC NIC에 배포판 libvirt 필터 `clean-traffic`과 attachment IP를 선언하며, 데몬 기동과
  `vpc.reconcile`이 기존 VM 정의를 고친다. 필터 정의가 없거나 다른 선언이 있으면 attachment를 격리해 **그 VM의 VPC 통신이
  끊긴다.** 올리기 전에 `sudo virsh nwfilter-list | grep -w clean-traffic`을 확인하고, 올린 뒤 VPC에 연결된 VM을 완전히
  종료하고 다시 시작한다. 절차는 가이드 "VPC NIC의 포트 결속".
- **VM 상태 DB 경로.** `[daemon]`이 아닌 섹션의 `db_path`는 이제 VM 상태 DB 경로로 쓰지 않는다. 그렇게 적어 둔 설치는
  `[daemon] db_path`로 옮긴다(그 DB에는 작업 잠금 표만 있어 옮길 데이터는 없다).
- **스크립트·자동화.** `pcvctl`은 모르는 옵션이 있으면 아무것도 보내지 않고 종료 코드 2로 끝난다(전역 옵션을 명령 뒤에 둔
  경우 포함). `purecvisorsd`는 인자를 받으면 기동하지 않는다. `container.env.list`는 ADMIN 전용이다.
- **저장소·망.** `storage.pool.create`는 `zpool`이 거절하는 디스크를 강제로 덮어쓰지 않는다. `storage.pool.destroy`와
  `storage.zvol.delete`는 사용 중이면 거절하며 기본 설정이 가리키는 풀(`pcvpool`)은 제품으로 지울 수 없다.
  `network.delete`·`network.mode_set`은 제품이 만든 브리지만, `network.qos.*`는 제품 인터페이스만 받는다. DNS를 켠
  NAT·isolated 망 생성은 거절한다.
- **컨테이너 환경 변수에 비밀을 둔 호스트**에 비ADMIN 계정이나 API 키가 있었다면 그 값의 교체를 검토한다(아래 "보안").
- **이미 만들어진 규칙은 바꾸지 않는다.** 포트가 `*`인 방화벽 규칙, `port_start`가 0이고 `port_end`가 0이 아닌 보안 그룹
  규칙은 의도한 것인지 확인하고 필요하면 다시 만든다.

### 보안

- `container.env.list`(REST `GET /api/v1/containers/{이름}/env`)가 VIEWER 등급이었고 소유자를 확인하지 않아, 인증된
  계정이면 어느 컨테이너든 환경 변수의 이름과 값을 읽을 수 있었다. 이제 ADMIN만 부른다.
- 형식이 틀린 요청 문자열을 생략으로 읽지 않고 거절한다. `auth.totp.*`의 `username`이 문자열이 아니면 전에는 데몬이 비정상
  종료할 수 있었다. `vm.snapshot.delete_all`의 문자열이 아닌 `prefix`는 전에는 "거르지 않음"으로 읽혀 모든 스냅샷이 삭제
  대상이 됐다.
- Web UI 방화벽 정책 편집과 `pcvctl security-group rule add --port`의 숫자가 아닌 포트 글이 **전 포트 허용** 규칙이 되던
  것을 막는다. 서버도 포트 시작 없이 끝만 있는 규칙과 범위를 벗어난 값을 거절한다.
- 비ADMIN의 `qos.tenant.get`은 자기 테넌트만, `template.history`는 볼 수 있는 템플릿만 돌려준다. `network.info`·
  `network.qos.get`은 이름 규칙 밖의 인터페이스 이름을 거절한다.
- REST 본문 상한(1MB)을 받는 동안 적용한다 — 평문 HTTP는 400과 `Connection: close`, HTTPS 직접 연결은 응답 없이 끊긴다.
  RBAC 400·403과 미들웨어 오류 응답에도 보안 헤더를 붙인다.
- 인증하지 않은 VNC 연결을 접속 주소마다 2개로 제한한다. 역할 낮추기·세션 폐기·로그아웃·비밀번호 변경 뒤 해당 콘솔을
  닫는다(남는 경우는 가이드 "열린 VNC 콘솔과 접속 한도").
- 보안 그룹 하나의 적재 실패가 다른 VM의 필터까지 풀지 않는다. 실패한 그룹의 VM은 차단되고 주기 재동기화가 다시 싣는다.
  보안 그룹 DB를 읽지 못하면 nftables를 바꾸지 않고 필터에 반영되는 변경을 거절한다.
- `vm.start`의 `bridge_name`과 `container.create`는 VPC 관리 브리지를 −32002로 거절한다. Local VPC Linux backend의
  게스트 트래픽 필터와 DHCP를 좁히고 attachment의 MAC·IP를 포트에 묶는다.
- 웹 푸시는 보내기 직전에도 내부·예약 대역 판정을 한다. 감사 로그 파일 권한을 0640으로 맞추고, 성공한 로그인의 감사 행에
  요청 주소를 남긴다. 로그아웃·세션 만료 때 알림 센터·이벤트 로그·셸 요약을 비우고 늦은 401이 새 로그인을 지우지 않는다.
- deb 빌드는 데몬이 libcap 없이 빌드됐으면 실패한다.

### 데이터·호스트 보호

- `zfs snapshot`·`rollback`·`clone`·`rename`도 `create`·`destroy`와 같은 풀 락을 지난다. 풀이 바쁘면 Job은 최대 5분, 응답을
  기다리는 RPC는 5초 뒤 실패한다. 롤백은 클라이언트 응답 시간보다 오래 걸릴 수 있으므로 결과를 VM·컨테이너 상태와 감사
  기록으로 확인한다.
- `storage.pool.destroy`는 데이터셋·볼륨·스냅샷·파일이 남았거나, 설정이 그 풀을 가리키거나, 확인할 수 없으면 거절하고
  `zpool destroy -f`를 쓰지 않는다. `storage.zvol.delete`는 정의된 VM의 디스크가 가리키는 zvol을 지우지 않는다.
  `storage.pool.create`는 강제 옵션을 붙이지 않는다.
- `sriov.disable`·`sriov.enable`은 그 PF의 VF가 passthrough 드라이버에 bind돼 있으면 거절하고, `sriov.detach`는 실행 중인
  다른 VM이 쓰는 VF의 드라이버를 되돌리지 않는다.
- 절전(PMSUSPENDED)·종료 중·크래시 VM의 롤백·복원·삭제는 먼저 정지한다. 정지를 확인하지 못하거나 managed save 이미지가
  있으면 롤백·복원을 거절하고 디스크를 그대로 둔다.
- `container.list`가 호스트 전체 `zfs mount -a`를 실행하지 않는다 — 마운트되지 않은 컨테이너 데이터셋만 마운트한다.
- `container.env.set`·`env.delete`는 링크·남의 소유·하드 링크 config를 거절하고, 저장 실패를 성공으로 답하지 않는다.
- `network.delete`·`network.mode_set`은 제품 기록이 없는 브리지(`virbr0`·`lxcbr0`·호스트에서 만든 브리지)를 거절한다.
  폐기 예정인 `network.qos.set`·`network.qos.remove`는 제품 인터페이스만 받고, 순찰이 빈 테넌트 QoS 클래스를 걷는다.
- 가이드 §10.13에 제품이 호스트에 남기는 변경, 제거 뒤 남는 객체와 손으로 지우는 명령을 적었다. 미등록 자원 목록은 VPC
  관리 브리지를 내놓지 않는다.

### 수정

- OVN VPC에 VM을 연결하다 실패하면 풀 수 없던 상태를 고쳤다(포트 생성부터 방화벽 그룹 추가까지 한 transaction). 이미 그
  상태인 연결은 `ovn-nbctl lsp-del <attachment id>` 뒤 `pcvctl vpc attachment-delete`로 푼다.
- `jobs.cancel`은 실행 중인 통합 Job에 성공을 돌려주지 않고 거절한다 — 작업은 전에도 멈추지 않았고, 늦은 결과가 격리 항목으로
  쌓여 새 Job 접수가 거부될 수 있었다.
- `vm_state.db`를 열지 못하면 잠금 없이 진행하지 않고 메모리 잠금으로 직렬화한다(기동 로그에 CRITICAL).
- 기동 때 이전 기본 망 dnsmasq가 늦게 끝나도 DHCP·DNS를 다시 세운다.
- `backup.replicate`는 원격의 최신 스냅샷을 확인하지 못하면 실패로 보고하고 원격 보존 정리를 하지 않는다.
- `vm.import.ova`가 VM 소유자를 기록한다(OVA 가져오기에는 `virtinst` 패키지가 필요하다). 이 수정 전에 가져온 VM의 소유자는
  ADMIN이 `vm.owner.set`으로 지정한다. `-`로 시작하는 새 VM 이름은 거절한다.
- `config.backup`이 복사 실패를 성공으로 응답하지 않는다. 프로세스가 많은 호스트에서도 VM 프로세스를 수집한다.
- `vm.config.history` 저장소 상태 지표가 기동 뒤에도 나온다. 모르는 AI 공급자 이름이 든 `agent.config.set`은 거절한다.
- `proxy_auth_secret`을 설정했는데 신뢰 프록시가 인증 헤더 없이 전달 헤더를 보내면 경고 로그를 남긴다.
- `pcvctl --batch`는 너무 긴 줄과 NUL이 든 줄을 실행하지 않는다. 표·필드 출력의 제어문자는 `?`로 치환한다.
- DPDK를 쓰지 않는 호스트의 불필요한 기동 WARN을 없앴다. REST 앞단의 `vm.limit` 등급을 디스패처와 맞췄다.

### Web UI

- 폭 600px 이하에서도 로그아웃할 수 있다(홈 탭 아래 '계정' 줄).
- 값이 없는 CPU·메모리를 0%로 보이지 않고 `—`로 보인다. VM 목록의 CPU는 최근 VM 진단 값을 쓰며 60초가 지나면 `—`다.
- 조회 실패 안내가 모든 테마에서 읽힌다. 늘 비어 있던 저장소 모니터링의 `ZFS inflight lock` 패널을 뺐다(지표는 그대로).

### 시험·도구

- `make test-auto`·`test-tap`·`memcheck`·`memcheck-sharded`·`coverage`의 root 시험 단계도 운영 상태 경로를 가린 사설 mount
  공간에서 돈다.
- 요청 처리 파일의 형식 확인 없는 문자열 읽기가 늘면 실패하는 게이트(`make check-rpc-string-getter`)를 더했다.

### 2.2.1로 되돌릴 때

- 데몬을 멈추고 설정과 `/var/lib/purecvisor`를 백업한 뒤 이전 패키지를 설치한다.
- 기존 DB의 표와 열은 바뀌지 않는다. 새 `vm_config_history.db`와 키 파일 `vm_config_history.key`는 2.2.1이 읽지 않고
  남는다. `daemon.conf`의 `[vm_config_history]`·`[dpdk] vhost_pmd_affinity`는 2.2.1에서 쓰이지 않는다.
- PMD 정렬이 쓴 OVS port 설정과 VPC NIC에 더한 `<filterref>` 선언은 남는다(`<filterref>`는 libvirt가 계속 적용한다 —
  걷으려면 VM 정의에서 지우고 VM을 다시 시작한다. PMD 정렬의 수동 되돌림은 가이드 6.8.1).
- 전용 브리지를 위해 운영자가 둔 NetworkManager 설정은 그대로 남는다.

## 2026-11-18 2.2.1 이후 main 변경

새 릴리스가 아니었다. 아래 변경은 2.2.1 태그 뒤 공개 main에 들어갔고 2.2.2 릴리스에 포함됐다.

- `make bpf`가 두 BPF 소스와 `build/bpf/vmlinux.h`를 사용자별 고정 스테이징 경로(`BPF_STAGE`, 기본
  `/tmp/purecvisor-bpf-stage-<uid>`)에 복사해 그 안에서 컴파일한다(`flock`으로 동시 빌드를 줄 세움). clang 21 BPF
  백엔드가 `.BTF` 타입 번호 순서를 작업 디렉터리의 실제 절대 경로에 따라 다르게 내서, 같은 소스라도 체크아웃 경로마다
  `pcv_lsm.bpf.o` 바이트가 달랐다(공유 브리지 오브젝트는 이미 같았다). 이제 같은 호스트·커널·빌드 사용자에서는 경로와
  무관하게 같은 바이트가 나온다. 배포 계약 시험(`test_deploy_runtime_prereq_contract.sh`)이 고정 경로 컴파일을
  단언한다. 게시된 2.2.1 BPF tarball은 바뀌지 않으며, 다음 릴리스의 BPF 객체가 이 방식으로 빌드된다.
- 데몬을 띄우는 통합 시험이 공용 격리 데몬 하네스(`tests/integration/lib/pcv_isolated_daemon.sh`)를 쓴다. 시험용
  데몬을 사설 user·net·pid·ipc 네임스페이스와 운영 상태 경로를 가린 bwrap 샌드박스에서 띄운다. 이전 형태의 시험 13개
  (API 키 role 집행, 백업 보존, CLI 인자 적용, graceful drain, JSON ingress 경계, QoS 재수화, 세션 revoke, 스냅샷
  검증, TOTP 로그인, 사용자 세션 revoke, `vm.batch` 팬아웃, `vm.create` ISO 검증, VM 잠금 교차 해제)는 호스트
  네트워크 네임스페이스에서 데몬을 띄워 VPC 기동 수렴(nft)이 권한 오류로 멈췄고 데몬 기동 뒤 단계가 실행되지 않았다.
  2.2.1 기능의 E2E 4개(VM 진단, 주체 이름 공간, VM 읽기 범위, 부팅 뒤 자동 시작)를 더했고, `scripts/run_auto_tests.sh`가
  같은 probe로 하네스를 쓸 수 없는 호스트에서는 사유와 함께 SKIP한다. Ubuntu의 `bwrap-userns-restrict` AppArmor
  환경에서는 `sudo scripts/install_test_bwrap_profile.sh`로 시험 전용 bwrap 사본과 그 사본에만 적용되는 프로파일을
  설치한다(`--remove`로 제거). 상태 폴더가 LSM 감시 경로와 다른 tmpfs인지 보는 검사와 그 계약 시험
  (`scripts/tests/test_iso_state_fs_contract.py`)을 더했다. 절차는 검증 정책 4.27절.
- 격리 데몬 하네스로 도는 통합 시험 28개를 더 실었다: 비동기 작업 감사 행위자, 지운 주체의 토큰·세션 거부, 세션 단위
  로그아웃, 백업 복제 SSH 호스트 키 고정, 컨테이너 유닛 시작, LXC unprivileged 생성 정책,
  CLI·화면 본문·help REST 예시의 실데몬 계약 대조, 데몬 견고성(실패 입력), DPDK 관리 NIC 가드, libvirt DEGRADED 기동,
  메인 루프 정지 방지 1·2단계, 관리면 노출(수집기 정책·프록시 신뢰), OPERATOR 호스트 자원 참조 경계, 플러그인 API
  내보내기·종료 콜백, 계수기 정지·교체 직전 저장, 보안 일관성(행위자·역할·테넌트·웹훅),
  보안 사건 운영자 종결, 스냅샷 잠금 갱신·rollback 재기동 진입점, `vm.delete` Job, UUID 표기 VM 이름 거부, VPC 관리 대역
  보호·OVN 실패 폭발 반경·테넌트 주소 풀. `scripts/run_auto_tests.sh` Tier 1이 모두 `run_isolated_test`로 부른다.
  시험만 더했고 제품 코드는 바뀌지 않았다.
- 격리 데몬 하네스 시험 3개를 더 실었다: 컨테이너 명령 실행 격리(출력 상한·환경 차단·종료), 무인증 OPTIONS·401 반복 뒤
  데몬 생존, 컨테이너 볼륨 원본 링크 거절과 시작 전 재검사. `scripts/run_auto_tests.sh` Tier 1에 넣었다. 볼륨 원본
  시험은 샌드박스 훅 경로에 묶는 `pcvctl`이 시험을 실행하는 사용자 소유여야 한다(root로 실행하면 root 소유 사본을
  `PCVCTL_BIN`으로 준다). 시험만 더했다.
- 전체 아키텍처 그림 두 장(직접 HTTPS·NGINX)에 오프로드 레인 노드(동기 RPC 7레인)와 "Blocking sync read"·"Reply on main
  loop" 연결, dispatcher의 VM 읽기 범위, Monitoring의 VM 진단 표본기, `rbac.db`의 지운 이름 묘비
  (`deleted_user_names`), Job 결과의 행위자와 범위별 WebSocket 분배, Prometheus 수집의 호출자 범위를 더해 다시
  렌더했다. 가이드 1.2절 본문도 같은 내용을 적는다.
- (2026-11-19) **지표 의미 변경:** `purecvisor_healing_policy_triggered_total{policy}`가 이제 모드와 무관하게 정책 발동마다
  1 늘어난다. 전에는 dry-run 모드의 발동만 세어 active 모드 호스트에서는 늘 0이었다. 반영 뒤 active 호스트에서 이 계열이
  0에서 늘기 시작하므로, 이 값을 "dry-run에서 걸렸을 횟수"로 보던 패널·알림은 발동 수로 읽는다. 실제 조치 수는 그대로
  `purecvisor_healing_actions_total{policy,action}`이다. C 단위 시험 `/self_healing_restart/trigger_counted_in_active_mode`.
- (2026-11-19) `vm.memory.stats`가 조회만 한다. 전에는 조회할 때마다 그 VM의 게스트 balloon 통계 주기를 5초로 바꿔, 한 번
  조회한 VM은 재시작 전까지 주기가 바뀐 채 남았다. 응답에 `guest_stats`(bool, 추가 필드)를 더했다 — 게스트가 보고한
  값이 하나라도 있으면 `true`이고, 없는 게스트 값은 전처럼 응답에서 빠진다. **CLI 출력 변경:** `pcvctl vm memory-stats`는
  빠진 값을 `0` 대신 `-`로 찍고(plain·CSV 포함), `guest_stats`가 `false`면 표 아래에 "게스트 메모리 통계 없음" 안내를
  한 줄 더한다. 빠진 값을 `0`으로 받던 스크립트는 `-`를 처리해야 한다. Web UI 메모리 통계 창도 같은 안내를 보이고, 없음 `-`과 실제
  0을 구분한다. 계약 시험 `tests/test_vm_memstats_readonly.py`(`check-server-defect-contracts`).
- (2026-11-19) 이벤트 센터의 VM 행 CPU 칸이 늘 "미수집"이던 것을 고쳤다. 이미 받던 VM 진단(`monitor.vm.diag`) 응답의
  vCPU 대비 CPU 사용률로 채우고, 값이 없으면 `—`와 이유(첫 표본·정지·진단 실패 등)를 보인다. 대시보드 워크로드 표의
  VM CPU·메모리 칸도 같은 진단 응답으로 채운다. 대시보드는 진입 때 한 번과 기존 30초 느린 폴러가 대시보드 화면에 있을
  때만 진단을 다시 받는다(10초 안 중복 생략) — 보이는 대시보드 탭 하나당 감사 기록이 30초에 1행쯤 는다. 다른 화면이거나
  탭이 숨겨졌으면 늘지 않는다. 브라우저 UI 시험을 더했다.
- (2026-11-19) 시험 보강: 컨테이너 볼륨 원본 시험은 `pcvctl` 소유자가 시험 실행 사용자와 다르면 FAIL 대신 사유를 알리고
  SKIP한다. 주체 이름 공간 시험의 자리표시자 단계(M7d)를, 비ADMIN API 키 요청이 같은 이름 사용자의 테넌트를 빌리지
  않는다는 단언으로 바꿨다(같은 테넌트 사용자 대조 포함). gRPC VM 목록 단계(M8a)는 소유자 없는 VM이 OPERATOR 범위 밖인지도
  본다.
- (2026-11-20) **Prometheus 라벨 변경(VM 식별):** VM 계열에 libvirt UUID 라벨 `vm_uuid`가 붙는다 — VM 진단 counter 11종·
  gauge 3종, VM 네트워크 4종 `purecvisor_vm_net_*`, VM 종류 cgroup PSI 12종(`kind="vm"`). 라벨 묶음이 바뀌므로 Prometheus는
  반영 시점부터 새 시계열로 받는다(counter는 새 시계열에서 다시 시작). VM 종류 PSI의 `vm_name`은 cgroup scope에서 되돌린
  값(`_`·비ASCII가 빠지고 긴 이름은 잘림) 대신 libvirt 도메인과 맞춘 실제 VM 이름이고, 맞출 수 없는 scope의 값은 내지
  않는다. VM 진단·VM 네트워크·VM 종류 PSI 계열이 모두 실행 VM의 (이름, UUID) 순 앞 64대를 낸다. VM 종류 PSI 이상이
  자가치유로 넘기는 대상은 VM 이름이 아니라 UUID다. 이름으로 거르던 패널·알림과 라벨 전체로 맞추는 기록 규칙은
  가이드 8.1절 "Prometheus 출력 변경(2.2.2, VM 식별 라벨)"을 따라 고친다. C 단위 시험을 보강했다.
- (2026-11-20) 문서 화면(`ui/docs.html`)의 라이트 고정 색을 테마 토큰으로 옮겨 다크 테마의 글자·표·코드 대비를
  WCAG AA로 맞췄다. 브라우저 UI 시험 하네스가 `prefers-color-scheme`을 라이트로 고정해(시험 옵션으로 다크 지정) 실행
  환경의 색 구성표에 따라 접근성 시험 결과가 갈리지 않게 했고, 문서 화면 접근성 시험을 라이트·다크 두 사례로 돌린다.
- (2026-11-20) pre-commit 7단계 데몬 바이너리 크기 상한을 3 MiB(3,145,728 B)에서 3.5 MiB(3,670,016 B)로 올렸다. 이
  단계는 debug 빌드 데몬에서 디버그 정보·심볼표를 뺀 크기를 잰다. 2.2.1 뒤 공개 main은 3,023,304 B였고 아래 VM 구성 변경
  이력이 약 120 KB를 더해 3,146,248 B로 상한을 넘는다. 검사 방식은 그대로다. 가이드 품질 게이트 표를 맞췄다.
- (2026-11-20) **VM 구성 변경 이력:** VM 정의의 관측된 변화(vCPU·메모리·디스크·NIC·장치·한도·autostart·PCV metadata)를
  VM UUID 단위로 새 로컬 DB `vm_config_history.db`(0600, 지문용 소금은 같은 디렉터리의 0600 키 파일
  `vm_config_history.key`)에 기본 1년 보관한다. 허용 목록 필드만 저장하고 비밀을 운반할 수 있는 구간은 "바뀜" 지문만
  남긴다. VM 시작·정지만으로는 행이 생기지 않는다. 트리거는 libvirt 이벤트(DEFINED·UNDEFINED·장치·새 METADATA_CHANGE
  구독), VM 조작 요청의 의도와 완료, 15분 대조 스캔, 기동 기준선이며 기록하지 못한 구간은 `gaps[]` 공백으로 드러난다.
  조회는 RPC `vm.config.history.list`·`vm.config.history.get`(VIEWER, 행마다 기록 시점 소유자로 범위 판정), REST
  `GET /api/v1/vm-config-history`·`/api/v1/vm-config-history/{id}`·`/api/v1/vms/{name}/config-history`, `pcvctl vm
  config-history`·`config-history-show`, VM 상세 `타임라인` 탭 위 "구성 변경(서버 기록)" 절이다. 기존 브라우저 이벤트
  목록은 "이 브라우저의 최근 이벤트(힌트)"로 이름을 바꿨다. 설정 `[vm_config_history]`(기본 켜짐, 가이드 8.10.2), 지표
  `purecvisor_vm_config_history_*`. 외부 Prometheus·Grafana로 성능 이력을 보관하는 권장 구성은 가이드 8.10.1. C 단위 시험
  `/vm_config_history/*`, 계약 시험 3개(`check-server-defect-contracts`), 브라우저 UI 시험, 격리 데몬 E2E
  `tests/integration/test_vm_config_history.sh`(`run_auto_tests.sh` Tier 1)를 더했다. 이 E2E는 이벤트 listener를
  `test:///default`에 붙이는 시험 전용 환경 변수 `PCV_EVENTS_LIBVIRT_URI`를 쓴다(운영 unit은 설정하지 않는다).
- (2026-11-20) 공개 문서의 DB 경계를 SQLite 10개·영구 테이블 33개로 맞췄다: 데이터베이스 아키텍처 문서에 VM 구성 변경
  이력 DB 절을 더하고 DB 구성도·전체 아키텍처 그림 두 장(Operations DB에 `vm_config_history.db`)·가이드 1.2.4절·문서
  색인을 고쳤다.
- (2026-11-20) 가이드 15장 `pcvctl` 단계적 도움말 예시의 전체 명령 수를 실제 출력(33개 그룹·212개 명령, vm 그룹 44)에
  맞췄다(207 → 212).
- (2026-11-21) **DPDK VM 단위 PMD 정렬:** DPDK VM의 vhost-user 큐 2개를 OVS가 서로 다른 PMD에 나눠 맡기면 게스트의 한
  TCP 흐름에서 패킷 순서가 섞여 가짜 재전송이 생긴다. 정지 → 시작(`vm.start`) 때 그 VM의 관리형 port `dpdk-v-<vm>`에
  `other_config:pmd-rxq-affinity`와 소유 표시 `external_ids:purecvisor-pmd`를 QEMU 연결 전에 같은 OVS 트랜잭션으로 써서
  모든 수신 큐를 PMD 하나에 묶는다. VM 메모리 NUMA의 PMD를 먼저 고르고, `pmd-rxq-isolate=true`면 NUMA마다 PMD 하나를
  비고정 큐 몫으로 남긴다. 운영자가 직접 건 affinity는 덮거나 지우지 않고, PMD 조회 실패·시간 초과·사후 확인 불일치는
  경고와 함께 정렬만 건너뛴다(VM은 켜진다). 실행 중 VM의 `vm.start`·`vm.create`·데몬 재시작은 쓰지 않는다. 설정
  `daemon.conf`의 `[dpdk] vhost_pmd_affinity = auto | off`(기본 `auto`, `vm.start`마다 읽음). CPU 할당기는 PMD 코어(실제
  PMD ∪ `pmd-cpu-mask`)를 VM 전용 코어 후보에서 뺀다 — PMD를 격리 코어에 둔 호스트는 VM에 줄 전용 코어가 그만큼 줄고
  모자라면 핀 없이 시작하며 경고에 `excluded_as_pmd=N`이 남는다. 관측은 `dpdk.status`(`pcvctl dpdk status`)의
  `vhost_pmd_affinity`(VM 이름이 드는 항목은 ADMIN만), 값이 바뀔 때의 감사 `vm.dpdk_vhost.pmd`. 수동 즉시 롤백·부하 큰
  VM의 PMD 배치·`pmd-cpu-mask` 축소 손실 주의는 가이드 6.8.1절. 새 소스 `src/modules/network/dpdk_pmd.{c,h}`, C 단위 시험
  `/dpdk_pmd/*`와 `/dpdk/*`·`/cpu_allocator/*` 보강(PMD 배치 fixture `tests/fixtures/dpdk_pmd/`), `check-dpdk-owned-lifecycle`에
  정적 계약과 그 반사실 시험(`scripts/tests/test_dpdk_owned_lifecycle_pmd.py`)을 더했다.
- 2026-11-19 변경까지는 `vm.memory.stats` 응답의 `guest_stats` 필드 추가 말고는 RPC·REST·DB 스키마·`daemon.conf` 형식
  변경이 없었다. 2026-11-20 VM 구성 변경 이력이 조회 RPC 2개·REST 3개·`pcvctl` 명령 2개와 새 DB `vm_config_history.db`(+ 키
  파일), `daemon.conf`의 `[vm_config_history]` 절을 더했다(기존 RPC·REST·DB·설정 형식은 그대로다). 2026-11-21 PMD 정렬은
- (2026-11-21) **io_uring UDS 경로 정리:** 제출에 실패한 파일 read/write SQE를 소켓 래퍼처럼 NOP으로 바꿔 다음 제출에서
  실행되지 않게 했다. 완료 처리 쪽도 제출 잠금 아래에서 대기 작업을 꺼내고 callback은 잠금 밖에서 부른다(제출 스레드와의
  해시테이블 경합 제거). CQ가 넘쳐 커널 overflow 목록에 남은 완료는 제출이 멈춰도 `io_uring_get_events`로 옮겨 전달한다.
  ring 해제 때는 진행 중인 accept를 취소하고, callback에 넘기지 못한 accept 결과 FD를 닫는다. `main.c`가 쓰지 않고 버리던
  두 번째 ring 생성(기동 로그 `[main] io_uring initialized`)을 지웠다 — UDS 서버가 자기 ring을 소유한다. C 단위 시험
  `/uring/*` 5개 추가.
- (2026-11-21) **모니터링 차트 시간축:** 개요 차트의 X축 라벨이 고정 5초 간격(`-5s`, `now`)을 지어내지 않고 표본의 실제
  수집 시각(HH:MM:SS)을 쓴다. 노드마다 수집이 빠진 회차가 달라도 각 노드 값은 시각으로 맞춘 칸에 그린다. UI 시험
  `tests/ui/charts-time-axis.test.mjs` 추가.
- (2026-11-21) Local VPC 실호스트 시험(`tests/integration/test_vpc_live.sh`)의 하네스 수정: busybox 1.37 대화형 셸의 줄
  편집이 콘솔 입력을 삼키던 문제, 부팅 중 잘린 줄의 구문 오류로 게스트 init이 끝나던 문제, `pipefail`에서
  `nft list … | grep -q`가 SIGPIPE로 거짓 실패하던 문제를 고쳤다. 제품 코드는 바뀌지 않았다.
  `daemon.conf`의 `[dpdk]` 절과 `dpdk.status` 응답의 `vhost_pmd_affinity` 객체를 더했고 RPC·REST·DB는 그대로다. 2026-11-21 io_uring·차트 변경은
  RPC·REST·DB·설정 형식을 바꾸지 않았다. 제품 버전 문자열은 `2.2.1`을 유지하며 새 버전이나 태그는 발급하지 않았다.

## 2.2.1 기능 릴리스 — 2026-11-18

2.2.0 이후의 Single Edge 기능·보안·안정성 변경을 담은 기능 릴리스다. ADMIN이 아닌 계정의 VM 읽기 범위, 사용자·API
키 이름 규칙, Prometheus 출력 형식이 바뀌고 DB에 열 두 개와 표 하나가 더해진다(`user_version`은 그대로). 기존 RPC
메서드와 REST 경로는 그대로 쓸 수 있지만 일부 응답이 바뀐다. 업그레이드 전에 아래 "업그레이드 시 확인할 점"과
"2.2.0으로 되돌릴 때"를 확인한다. 2.2.0 뒤 공개 main에만 있던 변경(바로 아래 "2026-11-11 2.2.0 이후 main 변경")도 이
릴리스에 들어 있다.

### 신규 기능

- VM 진단을 더했다. 새 VIEWER RPC `monitor.vm.diag`(REST `GET /api/v1/monitor/vm-diag`, CLI
  `pcvctl monitor diag [--vm 이름]`)가 데몬이 5초마다 모은 표본에서 VM별 CPU %(vCPU 대비·호스트 대비), 디스크·네트워크
  속도와 지연, 메모리 네 값(지금 할당·게스트 안 사용 추정·게스트 가용·호스트 RSS), 데이터 품질(`ok`·`warming_up`·
  `partial`·`busy`·`stopped`), 잠정 경합 신호 7종과 호스트 할당률을 낸다. 요청마다 libvirt를 부르지 않는다. 웹 UI
  운영 개요에 "VM 자원" 절과 요약 띠 "VM 신호", VM 모니터에 VM 진단 표, VM 상세 `성능` 탭에 진단 속도를 그린다.
  설명은 가이드 8.1 "VM 진단".
- VM 소유자 이관 `vm.owner.set`(ADMIN)을 더했다. REST `PUT /api/v1/vms/{name}/owner`, CLI
  `pcvctl vm owner <vm> <owner> [--expect <이전 소유자>|--expect-none]`. 새 소유자는 존재하는 사용자여야 하고, 영구·실행
  중 정의를 함께 바꾸며, 성공하면 그 VM의 비ADMIN VNC 연결을 닫는다. ADMIN `vm.list`에 `owner` 칸이 생긴다.
- 호스트 재부팅 뒤 PCV 관리 브리지(기본 NAT `pcvnat0`, 물리 브리지, VPC Linux 브리지)에 붙은 autostart VM을 데몬이
  네트워크 준비를 마친 직후 부팅당 한 번 켠다. 이 브리지는 libvirt 자동 시작보다 늦게 생겨 그런 VM이 "No such device"로
  꺼진 채 남았다. 켜는 경로는 정식 `vm.start`(한 대씩, 감사 행위자 `system`)이고, 꺼진 이유가 `FAILED`(libvirt 자동 시작
  실패)인 VM만 켠다. 같은 부팅의 데몬 재시작·SIGUSR2는 다시 판정하지 않는다. 설정 `[network]
  vm_autostart_after_bootstrap`(기본 1), 감사 `vm.boot_autostart`, 지표 `purecvisor_vm_boot_autostart_total{result}`.
- 플러그인이 RPC 메서드를 등록하고 응답할 수 있다. 데몬 링크가 목록(`src/modules/plugin/pcv_plugin_exports.list`)의 세
  함수 `pcv_plugin_registry_add`·`pcv_plugin_respond_success`·`pcv_plugin_respond_error`만 동적 심볼로 내보낸다. 응답은
  정확히 한 번이고(응답 없이 돌아온 처리기에는 데몬이 −32603), 호출마다 감사 행과 RPC 지표가 남는다. 플러그인 ABI 버전은
  1 그대로이며 플러그인 메서드는 지금처럼 ADMIN만 부른다.
- 계정 없이 지운 사용자 이름을 닫는 `auth.deleted_name.add`(ADMIN, CLI `pcvctl auth retire-name <이름>`)와 지운 이름을
  일부러 되살리는 `auth.user.create`의 `reuse_deleted_name`(CLI `pcvctl auth create … --reuse-deleted-name`)을 더했다.

### 보안·동작

- ADMIN이 아닌 계정(VIEWER·OPERATOR)의 VM 읽기가 한 규칙을 따른다 — 자기가 만든 VM과 같은 테넌트 사용자가 소유한
  VM만 본다. 이전에는 표면마다 범위가 달라 일부 목록·지표·이벤트·수집기 경로가 다른 테넌트의 VM 정보를 비ADMIN에게
  주었다. 이제 VM 목록·단일 VM 조회 14개·Job·WebSocket 이벤트·`/metrics`가 같은 규칙으로 거른다. 소유자 없는 VM은
  ADMIN만 보고, 테넌트 없는 VIEWER는 VM을 보지 못하며, 테넌트 없는 OPERATOR는 자기가 만든 VM만 본다. 조작(시작·정지·
  삭제·콘솔)은 지금처럼 만든 사람과 ADMIN만 한다. 설명은 가이드 10.2 "VM 읽기 범위".
- 사용자·API 키·내부 행위자 이름이 한 이름 공간을 쓴다. 다른 종류와 같은 이름, 예약 이름(`grpc`·`local-admin`·
  `system`·`ai-agent`·`ai-ops`·`-`), 지운 사용자 이름(묘비)은 만들 수 없다. API 키 호출자는 테넌트를 갖지 않는다(같은
  이름 사용자의 테넌트를 빌리지 않는다). 키 이름과 사용자 `tenant`는 자원 이름 규칙을 따르며 문자열이 아닌 `tenant`는
  −32602다. gRPC는 매핑 뒤 메서드 이름이 문법 밖이면 디스패처를 부르지 않고 오류 프레임을 보낸다.
- 셀프 가입(`POST /api/v1/auth/register`)은 가입할 수 없는 이름 전부를 같은 409 `username is reserved`로, 그 밖의
  실패를 500 `registration failed` 고정 문구로 답한다.
- 플러그인 디렉터리와 그 위 모든 성분(`/`까지)·`.so`는 소유자 root·그룹/기타 쓰기 없음이어야 로딩한다(어기면 감사
  `plugin.load` 코드 7·8로 건너뛴다). 이름이 빈 플러그인도 거부한다(코드 9). 데몬은 검사한 그 파일을 연다.
- 비ADMIN의 VM 읽기 범위 판정은 메인 루프 밖에서 돈다. 메모리·sqlite만 읽는 목록 RPC용 실행 줄 `범위 읽기`(2칸)가
  생기고 `monitor.vm.diag`가 그리로 옮긴다.

### 수정

- `vm.metrics`가 게스트 메모리 통계가 없을 때 할당량의 20%를 지어내지 않는다 — `mem`은 −1이고 새 필드 `mem_source`가
  원천을 알린다. 디스크·네트워크는 정의의 모든 디스크·인터페이스 합이다. `monitor.metrics`의 `mem_used_mb`는 게스트 안
  사용 추정(없으면 −1)이고 지금 할당은 새 필드 `mem_alloc_mb`다. 웹 UI·CLI는 값 없음을 `—`·`N/A`로 보인다.
- REST `GET /api/v1/monitor/metrics?vm_id=<이름>`이 늘 −32602로 실패하던 것을 고쳤다.
- 웹 UI 모니터의 디스크·네트워크 순위 표가 늘 0이던 것을 고쳤다. 호스트 네트워크 속도는 실제 경과로 계산하고 첫 표본과
  카운터 재설정에서 `0` 대신 `—`를 보인다.
- 빈 아이디·비밀번호 로그인이 데몬 로그에 GLib CRITICAL을 남기던 것을 고쳤다. 응답(401, 잠긴 이름이면 429)과 실패 기록은
  그대로다.
- `pcvctl iso list`의 표가 줄마다 `(null)`이고 plain 출력이 비정상 종료하던 것을 고쳤다.
- 누적 지표 계수기가 60초마다만 저장돼 정지·재시작·SIGUSR2 직전 최대 60초의 증가분이 사라지던 것을 고쳤다. 정지 정리와
  교체 직전에도 저장한다.
- 데몬 정지 때 플러그인 종료 콜백 `pcv_plugin_shutdown()`을 정확히 한 번 부른다(SIGUSR2 교체에서는 부르지 않는다).
- 거절된 플러그인(`dlclose`로 내려가지 않는 `.so`)의 파일 번호가 다음 `.so`에 다시 쓰여 뒤쪽 플러그인이 모두 거절되던
  것을 고쳤다. 데몬이 연 플러그인 파일은 성공·거절과 무관하게 정지 때까지 열어 둔다.

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.2.1_amd64.deb`로 설치한 뒤 `sudo systemctl restart purecvisorsd`로 실행
  중인 데몬을 새 바이너리로 바꾼다. 기존 `daemon.conf`와 데이터는 보존된다.
- **DB.** 기동 때 Job 상태 DB의 `jobs`에 `actor`·`actor_tenant` 열을, RBAC DB에 지운 이름 표 `deleted_user_names`를
  없을 때만 더한다. 두 DB의 `user_version`은 바뀌지 않는다. 그 전에 쌓인 Job(행위자 없음)은 ADMIN만 본다.
- **VM 읽기 범위.** 소유자 없는 VM과 테넌트 없는 계정의 VM이 비ADMIN 화면에서 사라진다. 반영 직후 ADMIN으로 `vm.list`의
  `owner`를 보고 넘길 VM을 `vm.owner.set`으로 정하고, `pcvctl --format=json auth list`로 OPERATOR·VIEWER 계정의
  `tenant`를 확인한다. OPERATOR의 VM 읽기 거절 문구가 `Permission denied: VM not found or not visible`(−32006)로 바뀐다.
  비ADMIN의 `vm.metrics`·`vm.sla.report`는 없는 VM에 0값 성공 대신 이 오류다. 절차는 가이드 10.2 "업그레이드
  절차(VM 읽기 범위, ADMIN)".
- **외부 Prometheus.** 비ADMIN 토큰으로 긁는 `/metrics`는 보이는 VM의 계열만 담고, 권한 0·1 API 키에는 테넌트가 없어
  VM 계열이 사라진다. `/internal/vms`·`/internal/telemetry`는 비ADMIN 토큰에 403, `/health/recent-errors`는 자기 실패만
  준다. VM 계열이 필요하면 같은 호스트에서 데몬 리스너(`127.0.0.1:8080`)로 곧장 붙는 스크레이퍼를 쓴다(가이드 8.10).
  `[metrics] auth=none`은 기동 경고에 모든 테넌트 VM 계열 공개를 함께 남긴다.
- **Prometheus 출력 형식.** 원천 누적 `_total` 이름의 TYPE이 gauge에서 counter로 바뀐다(값 그대로 — 패널은 `rate()`·
  `increase()`로). 같은 이름의 계열이 한 덩어리로 나오고 `# TYPE`은 이름마다 한 번이다. 호스트 CPU%·메모리%가 한 번만
  나온다. `purecvisor_circuit_breaker_failures_total`은 `purecvisor_circuit_breaker_consecutive_failures`(gauge)로
  바뀐다. healing·agent 계수는 라벨별로 센다. 라벨 값의 `\`·`"`·줄바꿈을 이스케이프한다. 새 VM·호스트·표본기 계열이
  생긴다. 전체 목록은 가이드 8.1 "Prometheus 출력 변경".
- **이름 규칙.** 사용자와 같은 이름의 API 키, 키와 같은 이름의 사용자, 예약 이름 계정·키, 플래그 없는 지운 이름 재생성,
  규칙 밖 키 이름·사용자 테넌트가 생성 시점에 거절된다. 비ADMIN API 키는 테넌트가 없어 테넌트가 필요한 작업(VM 생성의
  기본 브리지 판정, 호스트 자원 참조, VPC 테넌트 작업)이 거절된다. 이미 있는 겹침은 그대로 인증되며 데몬이 기동 때 겹침
  수만 로그 한 줄로 남긴다. 지운 부트스트랩 관리자는 재기동으로 되살아나지 않는다(가이드 10.2 "주체 이름 규칙과 지운
  이름").
- **부팅 뒤 자동 시작.** 이 판을 처음 반영한 기동은 판정 표지 `/var/lib/purecvisor/vm_boot_autostart.json`만 쓰고 VM을
  켜지 않는다(`record_only`). 보완 시작은 그다음 재부팅부터다. 끄려면 `[network] vm_autostart_after_bootstrap = 0`.
- 지표 레지스트리 슬롯이 4096에서 8192로 늘어 그 정적 배열이 약 3.3 MB(전의 약 두 배)다.
- BPF 소스는 2.1.0부터 같다. 선택형 BPF tarball의 객체·manifest는 2.2.0 tarball과 바이트 동일하므로 설치된 BPF
  객체를 그대로 써도 된다.
- 웹 UI 정적 자산의 버전 표기가 `2.2.1`로 바뀐다. 업그레이드 뒤 브라우저를 새로고침해 새 UI를 받는다.

### 2.2.0으로 되돌릴 때

- 데몬을 멈춘 뒤 `/var/lib/purecvisor/vm_boot_autostart.json`을 지운다. 남겨 두면 되돌림 → 재부팅 → 다시 올릴 때 꺼 둔
  PCV 브리지 autostart VM이 켜질 수 있다.
- 업그레이드 전에 `/var/lib/purecvisor/prom_counters.json` 사본을 두고, 되돌릴 때 2.2.0 데몬을 띄우기 전에 사본으로
  되돌린다. 그대로 두면 라벨별 counter 때문에 렌더마다 `Metric type mismatch` 경고가 찍힐 수 있다.
- Job DB의 `actor`·`actor_tenant` 열과 RBAC DB의 `deleted_user_names` 표는 남지만 2.2.0 동작에 영향이 없다. 비ADMIN VM
  읽기 범위와 이름 규칙은 2.2.0 동작으로 돌아간다. `vm.owner.set`으로 바꾼 소유자는 그대로다.
- 2.2.0 패키지를 다시 설치하고(`sudo apt install --allow-downgrades ./purecvisor-single_2.2.0_amd64.deb`) 데몬을
  재시작한다.

## 2026-11-11 2.2.0 이후 main 변경

새 릴리스가 아니었다. 아래 변경은 2.2.0 태그 뒤 공개 main에 들어갔고 2.2.1 릴리스에 포함됐다.

- ZFS 풀 잠금의 자가 초기화를 스레드 안전하게 고쳤다. 초기화 전에 여러 스레드가 동시에 첫 `pcv_zfs_pool_lock()`을
  부르면 잠금 표와 등록 뮤텍스가 두 번 만들어져 같은 풀을 두 스레드가 함께 잠글 수 있었다. 이제 초기화와 종료가 정적
  잠금 아래 이중 확인으로 한 번만 일어난다. 데몬은 시작할 때 먼저 초기화하므로 운영 경로에서는 드러나지 않던 결함이다.
  C 시험 `/zfs_exec/lazy_init_is_thread_safe`를 더했다.
- `/rbac_totp` C 시험의 복구 코드·브루트 잠금·해제 leaf가 앞 leaf가 남긴 상태에 기대지 않고 각자 픽스처를 만든다.
  하나만 골라 실행(`-p /rbac_totp/<leaf>`)해도 통과한다. 단언은 그대로다.
- 브라우저 UI 시험 8개를 더했다(`tests/ui/*.test.mjs` 69개 → 77개): API 조회 실패와 빈 결과의 구분, 컨테이너 권한
  표시와 생성 요청, 화면 요청 본문과 서버 계약, API 카탈로그 '실행'의 확인 단계, 작업 실패 사유 표시, 목록이 바뀌거나
  다시 그려질 때 VM 작업 대상 고정(두 파일), 주기 WebSocket 메시지 처리. UI 코드는 바뀌지 않았다.
- 도움말 화면 모니터링 카드의 "노출 엔드포인트"를 `/metrics`에서 전체 경로 `/api/v1/metrics`로 고쳤다. `/metrics`는
  토큰 없이 401, 토큰을 붙여도 404다. REST 표는 머리에 보이는 `/api/v1` 기준 상대 경로라 그대로다. 도움말 계약 시험이
  카드 값을 실제 REST 경로와 대조한다.
- 시험·게이트 자료를 정리했다. 호스트 격리 게이트의 반사실 시험(`scripts/tests/test_test_hermetic.py`)은 이 저장소
  이력에 없는 커밋을 읽어 7건을 건너뛰었다 — 고친 시험의 수정 전 leaf를 고정 fixture(`tests/fixtures/test_hermetic_pre_fix/`)로
  두어 항상 돈다. 분할 대상 설정(`scripts/split/targets/*.toml`)에서 분할 도구가 쓰는 머리 주석 틀과 없는 manifest
  경로를 지웠다(시험·게이트가 읽는 값은 그대로). `scripts/fe_rpc_params_uncovered.txt` 사유·`contracts/safety_controls_baseline.txt`
  주석·JSON ingress 통합 시험 출력에서 이 저장소에 없는 시험과 내부 작업 이름을 지웠다(게이트·시험 동작은 그대로).
- 문서 사이트(purecvisor.site)와 사용 가이드(`docs/GUIDE.md`, Web UI 가이드 `ui/guide-content.md` — 두 파일에 같은
  문장)를 2.2.0 소스와 대조해 고쳤다. 따라 하면 실패하던 명령·옵션·RPC·REST 경로·설정 키·메트릭 이름·출력 예를 바로잡았다
  (빠른 시작의 VM 생성에 `--qos_min_mbps`·`--qos_max_mbps` 추가, 등록되지 않은 `telemetry.host` 대신 `monitor.fleet`,
  Ubuntu 26.04에 없는 `lxc-utils` 패키지 삭제, 없는 `completion/`을 설치하는 `make install-completion` 안내를 대화형
  셸의 Tab 완성으로 교체, `daemon.conf`에 없는 `[cpu]` 절 삭제 등). 2.2.0에서 빠졌거나 낡은 안내(2.1.0→2.2.0과 2.0.4
  이하의 업그레이드 순서, deb 설치의 BPF 객체, deb 밖 설치의 `purecvisor-lxc@.service`·`97-sandbox.conf`, 릴리스 태그
  `v2.2.0`)를 보탰고 오타·예시 이름·서식도 고쳤다. 첫 화면의 `16개 검증 영상` 띄어쓰기와 DB 구조 문서 제목의 제품
  표기(`PureCVisor`)도 고쳤다.
- 공개 경계를 정리했다. 가이드에 남아 있던 내부 작업 ID, 이 저장소에 없는 ADR 번호, Single Edge에 없는 클러스터 기능
  안내(STONITH 절·CLI 클러스터 표·`[cluster]` 설정 절 등)를 지웠다. 통합 시험 출력과 `scripts/run_auto_tests.sh` 실행
  라벨의 내부 작업 ID를 기능 이름으로 바꾸고, JSON ingress 경계 통합 시험 파일 이름도
  `tests/integration/test_json_ingress_boundary.sh`로 바꿨다(시험 동작과 판정은 그대로).
- 문서 사이트 틀을 다듬었다. 문서 22쪽과 404의 `hreflang` 대체 링크가 만들지 않는 언어판(`/getting-started/…`,
  `/en/getting-started/…`, `/404/`)을 가리키지 않는다 — 빌드된 페이지만 남기며 첫 화면 `/`·`/ko/`·`/en/`은 그대로다.
  사이트 검사가 HTML과 sitemap의 모든 `rel=alternate` 대상이 빌드 산출물에 있는지, 헤더 메뉴의 모든 `#앵커`가 대상
  페이지에 있는지 본다. 헤더 메뉴 `Single Edge 경계`·`서비스 시작 흐름`(영어 `Single Edge boundaries`·
  `Start the service`)은 1.2.5절과 2.5절(systemd 서비스 설치)로 간다. 영어 첫 화면에 "Documentation is in Korean."
  한 줄, 404에 영어 문구를 더했다. 한국어 테마 선택 글자가 잘리지 않게 폭을 넓혔고, 내용이 좁은 문서 표는 바깥
  테두리가 내용 폭에 맞는다(넓은 표는 그대로 가로 스크롤).
- 사용 가이드(`docs/GUIDE.md`·`ui/guide-content.md`)를 더 고쳤다. ISO 목록 예시를 실제 JSON 항목(`name`·`path`·`dir`·
  `size_mb`)으로, 사용자 생성 예시의 평문 비밀번호를 환경 변수로 바꿨다. Local VPC CLI 검증 기록은 당시 17개 action
  (지금은 20개)으로 적고, 16.2 제목을 "주요 설정 키"로 바꿔 다른 장에서 설명하는 설정 절을 가리킨다. 확인할 수 없는
  누적 숫자("총 63건의 보안 고도화"), 도입 버전 표기 "(v1.0)" 17곳, iSCSI 안내 안의 문서 이력, 용어집의 클러스터
  용어(CAS·keepalived·Lease TTL·VIP·VRRP)를 지웠다. Web UI 배포 자산 목록에 설치되는 자산(`ui/offline.html`·
  `ui/maintenance.html`·`ui/maintenance-status.json`·`ui/style.css`·`ui/vnc-flow.mjs`·아키텍처 그림·`ui/vendor/qrcode/qrcode.js`)을
  더했다. S3 백업 제거 문장을 다듬고 네트워크 메트릭 이름 목록을 명령 블록에서 떼어 냈다.
- 가이드에 안내를 더했다. 1.4절에 명령 표기(데몬에 요청하는 `pcvctl`과 데몬 소켓 명령은 root 권한이 필요하고 예시는
  대부분 `sudo`를 생략), 6.5절부터 6.9절까지 첫머리에 Web UI 화면 경로, 8장 첫머리에 관제 메뉴 12개 화면과 관련 절을 잇는 표,
  21.1절에 줄 수가 리팩토링 당시 값이라는 안내.
- 알림 엔진·프로세스 모니터·호스트 지표 모듈에 남아 있던 내부 관측 전용 버퍼(활성 경보 전이 기록, 프로세스 모니터
  주기마다 `/proc`를 한 번 더 훑어 만들던 서비스 프로세스 목록, 1시간 호스트 지표 이력)를 지웠다. 공개 소스에서 읽는
  곳이 없던 코드이며 알림 이력·설정·ACK, 프로세스 상위 목록과 호스트 지표 조회는 그대로다. `make check-all`에
  `check-internal-monitoring-absent`를 더해(48게이트) 추적 파일에 이 버퍼의 식별자가 다시 들어오거나 남겨 둔 조회
  함수와 그 호출부가 사라지면 실패한다.
- RPC·REST·DB 스키마·`daemon.conf` 형식 변경은 없다. 제품 버전 문자열은 `2.2.0`을 유지하며 새 버전이나 태그는
  발급하지 않았다.

## 2.2.0 기능 릴리스 — 2026-11-11

2.1.0 이후의 Single Edge 기능·안정성 변경을 담은 기능 릴리스다. DB 스키마와 `daemon.conf` 형식은 바뀌지 않았고 새
설정 키도 없다. 기존 RPC 메서드와 REST 경로는 그대로 쓸 수 있지만 USB 장치 할당과 Windows 게스트 명령 실행의 동작이
바뀌었다. 업그레이드 전에 아래 "업그레이드 시 확인할 점"을 확인한다.

### 신규 기능

- 호스트 장치 화면과 조회를 추가했다. 웹 UI `인프라 > 호스트 장치`가 호스트의 GPU·USB·블루투스 장치를 장치 기준 표
  한 장으로 보이고(할당된 VM과 실행 중·영구·지금만·호스트에서 빠짐·옛 장치 번호 상태), 같은 화면에서 USB
  (`vm.usb.attach`·`detach`)와 GPU(`device.gpu.attach`·`detach`)를 할당·해제한다. 읽기 RPC `host.device.list`(VIEWER),
  REST `GET /api/v1/host/devices`, CLI `pcvctl host devices [--all]`가 같은 데이터를 준다. ADMIN이 아니면 자기 테넌트에
  허용된 장치 행만 보이고 VM 이름은 자기 VM 것만 보인다(남의 VM 할당은 "다른 VM", CLI `(other VM)`).
- USB 장치를 영구 할당한다. `vm.usb.attach`·`detach`가 실행 중 VM은 live와 영구 정의를, 꺼진 VM은 영구 정의를
  바꾼다. 선택 인자 `startup_policy`(`mandatory`·`requisite`·`optional`, 기본 `optional`)와 `persistent`(기본 `true`,
  `false`면 실행 중 VM의 live 정의에만 — CLI `--live-only`)를 더했다. `vm.usb.list`는 항목마다 `live`·`persistent`·
  `startup_policy`·`missing`을 보인다.
- Windows 게스트에서 명령을 실행한다. `vm.guest.exec`가 `guest-get-osinfo`로 Windows 게스트를 가려 PowerShell로
  실행하고(응답 `shell`·`os_id`), 여러 줄·따옴표·제어 문자가 섞인 명령을 그대로 보낸다. 출력은 늘 유효 UTF-8이며 원문이
  UTF-8이 아니면 원문 바이트를 `stdout_b64`·`stderr_b64`로 함께 싣는다.

### 안정성·동작

- USB 변경 두 RPC는 메인 루프가 아니라 새 1칸 실행 줄(VM 장치 변경, 대기 8)에서 돈다. `host.device.list`는 libvirt
  읽기 줄에서 돌고 외부 명령 없이 sysfs와 `pci.ids`·`usb.ids`만 읽는다.
- `vm.guest.exec`는 서버가 처리를 시작한 때부터 15초 안에 답한다. 그 안에 끝나지 않은 명령은 `exited: false`로
  돌아온다. 클라이언트 상한은 REST·CLI 20초, 웹 UI 25초다. 게스트 agent가 응답하지 않으면 명령을 보내지 않고
  −32000 `guest agent on '<vm>' is not responding: …`로 끝난다.
- 'GPU 장치' 화면의 패스스루 버튼은 호스트 장치 화면으로 옮기는 '호스트 장치에서 할당'이 됐고 VM 이름 입력은 빠졌다.
  같은 화면의 CLI 참조에 `pcvctl gpu attach`·`detach`를 적었다.
- `make test`의 root 단계는 운영 상태 경로를 빈 tmpfs로 가린 사설 mount 네임스페이스 안에서만 돈다. 컨테이너 rootfs
  시험은 만든 임시 트리를 지워 `/tmp`에 디렉터리를 남기지 않는다.
- 공개 문서 사이트 첫 화면을 글과 실제 Web UI 대시보드 화면(견본 데이터, 사이트 테마·언어별)의 2단 구성으로 바꿨다.

### 수정

- 웹 UI에서 숨긴 버전 배지가 빈 테두리로 보이던 것을 고쳤다(`.version-badge[hidden]`).
- `device.gpu.attach`·`detach`가 GPU의 IOMMU 그룹 링크를 장치 깊이와 무관하게 그룹 번호로 푼다. 이전에는 PCI 장치
  경로 깊이가 흔한 위치와 다른 GPU(루트 포트 바로 아래 내장 GPU, 카드 안 PCIe 스위치 뒤 GPU)가 "Cannot inspect IOMMU
  group"으로 할당·해제에 실패했다.

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.2.0_amd64.deb`로 설치한 뒤 `sudo systemctl restart purecvisorsd`로 실행
  중인 데몬을 새 바이너리로 바꾼다. DB 스키마 이관은 없고 기존 `daemon.conf`와 데이터는 보존된다.
- **업그레이드 전에 붙인 USB 장치는 live에만 있다**(`vm.usb.list`의 `persistent: false`). 같은 `usb-attach`를 한 번 더
  보내면 영구 정의에 저장된다. 그대로 두면 이전처럼 다음 정지 때 사라진다.
- 기본 `startup_policy`는 `optional`이다 — 장치가 빠져 있어도 VM이 시작하고 목록에 `missing: true`가 보인다. 장치가
  없으면 시작하지 않아야 하는 VM은 떼고 `--startup-policy mandatory`로 다시 붙인다.
- 같은 장치를 다시 붙여도 오류가 아니다(바꾼 것이 없으면 `live: false`·`config: false`). 2.1.0은 같은 장치를 다시
  붙이면 −32000(REST 500)이었다. 영구 정의의 정책이 다르면 −32002(REST 409)이므로 떼고 다시 붙여 정책을 바꾼다. detach는
  장치가 있는 쪽에서만 떼며 어디에도 없으면 −32000이다.
  `usb-list` plain·CSV 출력은 앞 두 칸 뒤에 `live,persistent,startup_policy,missing` 네 칸이 붙으므로 칸 수를 고정한
  스크립트는 고친다.
- Windows 게스트의 `pcvctl vm guest-exec`·`POST /api/v1/vms/{name}/guest-exec` `command`는 PowerShell 언어다. cmd 문법은
  `cmd /c "…"`로 감싼다. 종료 코드는 외부 명령 그대로이고, 외부 명령이 stderr에 쓴 줄은 텍스트로 오지만 그것만으로
  1이 되지 않는다. cmdlet 오류와 명령을 멈추는 오류(`throw`, `-ErrorAction Stop`)는 1이며 명령 안 `exit N`은 N이다.
  PowerShell 시작에 1–1.5초가 더 든다.
- 게스트 명령은 15초 안에 끝나지 않으면 `exited: false`로 돌아온다(2.1.0은 약 10초).
- 'GPU 장치' 화면의 'VFIO Passthrough' 버튼과 'VM Name' 입력이 없어졌다. `pcvctl gpu list|attach|detach`는 그대로다.
- `pcvctl host devices`의 STATE 칸은 영어 고정 토큰(`live`·`persistent`·`live-only`·`stale-address`·`not-on-host`·
  `host-display`·`driver=<이름>`·`vm-off`·`blocked=<이유>` 등)을 `;`로 잇는다. JSON은 전역 옵션
  `pcvctl --format=json host devices --all`이다.
- 케이블 재연결·펌웨어 업데이트로 장치가 다시 열거되면 실행 중 VM은 장치를 잃고 자동으로 다시 붙지 않는다. 호스트 장치
  화면은 그 상태를 "호스트에서 빠짐"·"옛 장치 번호"로 보이며 복구는 '해제' 뒤 '할당…'이다.
- BPF 소스는 2.1.0과 같다. 선택형 BPF tarball의 객체·manifest는 2.1.0 tarball과 바이트 동일하므로 2.1.0 BPF
  객체를 그대로 써도 된다.
- 웹 UI 정적 자산의 버전 표기가 `2.2.0`으로 바뀐다. 업그레이드 뒤 브라우저를 새로고침해 새 UI를 받는다.

### 2.1.0으로 되돌릴 때

- DB 스키마가 같으므로 2.1.0 패키지를 다시 설치하고 데몬을 재시작하면 된다.
- 2.2.0에서 영구 정의에 저장한 USB 항목(`startupPolicy` 포함)은 libvirt 도메인 정의에 그대로 남고, 2.1.0에서도 VM은 그
  정의대로 시작한다. 2.1.0의 `vm.usb.attach`는 live에만 붙이므로 영구 항목은 `virsh` 등으로 정리한다.

## 2.1.0 기능 릴리스 — 2026-11-09

2.0.4 이후의 Single Edge 기능·보안·안정성 변경을 담은 기능 릴리스다. 기존 RPC 메서드와 REST 경로는 그대로 쓸 수
있지만 일부 기본값과 응답 의미가 바뀌었고 DB 스키마가 확장됐다. `daemon.conf`는 그대로 읽으며 새 키는 모두 선택이다.
업그레이드 전에 아래 "업그레이드 시 확인할 점"과 "2.0.4로 되돌릴 때"를 확인한다.

### 구조

- REST·디스패처·VM 계열 내부 구현을 여러 변환 단위로 분할해 유지보수성과 빌드 범위를 개선했다. 공개 API 표면은
  동일하다.

### 신규 기능

- ADMIN 전용 VM 구성 관측(`vm.inspect`, `GET /api/v1/vms/{uuid}/inspection`, `pcvctl vm inspect`)을 추가했다.
- 세션 단위 로그아웃을 추가했다. `POST /api/v1/auth/logout`은 본문 `refresh_token`의 세션 하나만 폐기하고,
  `POST /api/v1/auth/logout/all`은 그 사용자의 세션을 모두 폐기한다.
- 백업 복제 대상 SSH 호스트 키 고정(`pcvctl backup hostkey scan|trust|list|remove`)을 추가했다.
- 컨테이너 볼륨 마운트 생명주기·실행 중 스냅샷 롤백·ZFS send/recv 복제 경로를 보강했다.
- 보안 사건 운영자 종결(`security.event.close`, `pcvctl security close`), 자가치유 상태 조회(`healing.status`),
  호스트 자원 등록(`pcvctl resource …`)과 테넌트 VPC 주소 풀(`pcvctl vpc pool-set|pool-list`)을 추가했다.

### 보안·격리

- 관리면 노출을 좁히고(nginx 공유 비밀 `X-PCV-Proxy-Auth`, `[server] trusted_proxies`) VPC 관리 대역을 보호한다.
- LXC 컨테이너를 기본 unprivileged로 만들고, 컨테이너를 전용 systemd 유닛 `purecvisor-lxc@.service`로 시작한다.
- OPERATOR의 호스트 자원 경계와 컨테이너 볼륨 원본 경계, VPC 테넌트 주소 풀·자원 등록을 도입했다.
- 보안 사건·감사 증가 상한과 사건 종료(`security.event.close`)를 추가하고, 인증 주체 존재 검사를 더했다.
- 데몬에 systemd 샌드박스 드롭인 `97-sandbox.conf`를 더했다.
- 감사 기록을 비동기 행위자로 분리해 요청 처리 지연을 줄였다.

### 안정성

- 메인 루프 정지를 막는 보강과 데몬 견고성 개선을 반영했다. 오래 걸리는 일부 RPC는 자원별 실행 줄에서 돌고,
  메인 루프 정지는 로그와 `purecvisor_mainloop_stalls_total` 지표로 드러난다.
- Job 결과를 별도 journal에 먼저 내구화하고, 재시작 때 결과가 확정되지 않은 이전 실행을 `interrupted`로 표시한다.
  종료된 Job 기록은 기본 30일 뒤 정리한다(`[daemon] job_retention_days`).

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.1.0_amd64.deb`로 설치한 뒤 `sudo systemctl restart purecvisorsd`로 실행
  중인 데몬을 새 바이너리로 바꾼다. 기존 `daemon.conf`와 데이터는 보존된다.
- **DB 스키마는 자동 이관된다.** 데몬 시작(자원 등록 DB는 첫 사용) 때 다음이 적용된다: Job 상태 DB(`pcv_jobs.db`)의
  열 4개·인덱스·`PRAGMA user_version=2`와 결과 journal, VM 상태 DB의 `vm_locks.owner` 열, RBAC DB의
  `identity_nonce` 열·`PRAGMA user_version=2`, Security DB의 `security_events` 열 6개·인덱스, 새 파일
  `resource_registry.db`. 자동 되돌림은 없으므로 **업그레이드 전에 데몬을 정지하고 `/var/lib/purecvisor/*.db*`
  (WAL 포함)를 백업**한다. 세부는 `docs/DATABASE_STRUCTURE.md`를 따른다.
- **모든 사용자가 한 번 다시 로그인한다.** RBAC 이관이 신원 세대 값이 없는 옛 refresh 세션을 폐기한다. 저장 역할이
  사용자 역할보다 높은 API 키는 한 번 낮춘다(낮춘 수는 기동 로그에 남는다). DB에 관리자 계정이 없을 때 설정값으로
  비상 토큰을 발급하던 fallback은 없어졌다 — 관리자는 `pcvctl auth create`(UDS)나 `admin_password` 시딩으로 만든다.
  Bearer만 보내는 `POST /api/v1/auth/logout`은 이제 그 access만 무효화한다. 전체 폐기는 `/auth/logout/all`을 쓴다.
- **패키지가 systemd 파일 두 개를 새로 설치한다.** 데몬 드롭인
  `/etc/systemd/system/purecvisorsd.service.d/97-sandbox.conf`(`NotifyAccess=main`, `SystemCallArchitectures=native`,
  `LockPersonality=yes`, `RestrictRealtime=yes`, `SystemCallFilter=~@swap @obsolete @cpu-emulation @module @raw-io`)와
  컨테이너 시작 유닛 `/etc/systemd/system/purecvisor-lxc@.service`다. 둘 다 dpkg conffile이며 설치 스크립트가
  `systemctl daemon-reload`를 한다. 샌드박스는 데몬을 재시작해야 적용된다. `container.exec`와 헬스 `exec` 프로브는
  이 필터를 물려받으므로 컨테이너 안 32비트 바이너리는 SIGSYS, `setarch`는 EPERM으로 실패한다. 필요하면 드롭인을
  지우고 `daemon-reload` 뒤 데몬을 재시작한다. deb 밖 설치는 두 파일을 직접 설치하고 `daemon-reload`한다 — 유닛
  파일이 없으면 컨테이너가 시작되지 않는다.
- **컨테이너 기본 격리가 unprivileged로 바뀐다**(`[container] rootless` 기본 `true`, 2.0.4는 `false`). 새 컨테이너를
  만들려면 `/etc/subuid`·`/etc/subgid`에 `root:100000:65536`(또는 `rootless_uid_start`·`rootless_uid_count`에
  맞춘 줄)이 있어야 하며, 없거나 다른 계정 범위와 겹치면 `container.create`가 privileged로 바꾸지 않고 −32002로
  거절한다. 이전 기본이 필요하면 `[container] rootless = false`를 둔다. 이미 있는 컨테이너의 격리 방식은 바뀌지 않으며
  목록의 `PRIV` 열로 구별한다. privileged 생성과 privileged·호스트 볼륨 컨테이너의 복제는 ADMIN 전용이다.
- **실행 중이던 컨테이너는 한 번 정지·시작한다.** 2.0.4 데몬이 띄운 컨테이너는 다음 정지·시작 전까지 전용 유닛 밖에서
  돈다.
- **`container.volume.attach`는 `readonly`를 생략하면 읽기 전용이다**(2.0.4는 읽기·쓰기). 쓰기 볼륨은
  `"readonly": false`(CLI `--rw`)를 명시한다.
- 컨테이너 생성·삭제·시작·정지와 NIC 작업의 잠금 충돌은 −32004(REST 409)로 통일됐다(2.0.4는 −32603, REST 500).
  500을 재시도 신호로 쓰던 자동화는 409로 옮긴다.
- **Prometheus 수집 인증 기본이 바뀐다.** `[metrics] auth` 기본이 `none`에서 `loopback`이 되어, 같은 호스트에서
  데몬 평문 리스너(`127.0.0.1:8080`)로 직접 온 요청만 토큰 없이 받는다. 원격·nginx 경유 수집은 토큰이 필요하다 —
  `auth.apikey.create`에 `role: 0`을 명시한 API 키를 Bearer로 보낸다. 이전 동작이 필요하면 `[metrics] auth = none`을
  명시한다. `/internal/vms`·`/internal/telemetry`·`/health/recent-errors`도 같은 규칙을 따른다.
- **nginx 외부 TLS 종료 설치본**은 기존 vhost의 server 블록에 `include /etc/nginx/snippets/purecvisor-proxy-auth.conf;`를
  더한 뒤 설치기(`scripts/install-nginx-termination.sh`)를 다시 실행하고 nginx reload·데몬 재시작 순으로 반영한다.
  include가 없으면 nginx 뒤 모든 클라이언트가 `127.0.0.1` 하나로 보인다.
- **백업 복제**: 업그레이드 직후에는 등록된 호스트 키가 없어 모든 `backup.replicate`가 −32012로 거절된다. 대상마다
  `pcvctl backup hostkey scan` → 지문 대조 → `pcvctl backup hostkey trust`를 한 번 한다.
- **OPERATOR 자원 경계**: 테넌트가 없는 OPERATOR는 이미지·ISO·OVA·저장 위치·PCI·USB·브리지 참조가 −32006, VPC
  조회·변경이 −32002로 거절된다. 업그레이드 직후 ADMIN이 테넌트 지정·자원 등록·VPC 주소 풀 배정을 한다(가이드
  10.2.1·6.12.2).
- **BPF 객체가 다시 빌드됐다.** LSM 사건 레코드의 끝 여유 공간에 파일시스템 장치 필드가 더해졌다. 레코드 크기(304바이트)와
  경로 위치는 그대로라 2.0.4 BPF 객체도 그대로 적재·동작하지만(장치 필드가 0이라 사건은 이전처럼 제출된다), 감시
  경로와 무관한 tmpfs의 같은 이름 파일 열기를 사건에서 거르려면 2.1.0 BPF tarball을 설치한다.
- 웹 UI 정적 자산의 버전 표기가 `2.1.0`로 바뀐다. 업그레이드 뒤 브라우저를 새로고침해 새 UI를 받는다.

### 2.0.4로 되돌릴 때

- 자동 되돌림(down-migration)은 없다. 확실한 방법은 2.0.4 패키지를 다시 설치하고 업그레이드 전에 떠 둔 DB 백업을
  복원하는 것이다. 그 사이 생긴 Job·감사·보안 사건 이력은 따로 보관해 대조한다. 되돌리기 전에 볼륨을 쓰는 컨테이너를
  정지한다(2.1.0 데몬이 정지 때 staging을 정리한다).
- 백업 없이 2.0.4 바이너리로 돌아가도 DB는 열린다. 더해진 열은 모두 기본값이 있고 2.0.4는 열 이름을 명시해 읽고
  쓰기 때문이다. 다만 다음이 남는다.
  - Job 상태 DB: 2.0.4는 `interrupted` 상태를 알 수 없는 값으로 읽고, 그 사이 쓴 Job 행에는 세대·method 값이 비어
    있다.
  - RBAC DB: 낮춘 API 키 역할은 되돌아가지 않는다. 2.0.4에서 만든 계정과 세션은 다시 2.1.0으로 올릴 때 이관되어 그
    세션이 폐기된다(재로그인).
  - `resource_registry.db`: 2.0.4는 이 파일을 쓰지 않으므로 OPERATOR 호스트 자원 경계와 테넌트 VPC 주소 풀이 적용되지
    않는다. 파일은 지우지 말고 보존한다 — 다시 올리면 그대로 열린다.
  - `[metrics] auth`, 컨테이너 `rootless`, 볼륨 `readonly` 기본값은 2.0.4 기본으로 돌아간다.
- dpkg는 새 패키지에 없는 conffile을 지우지 않으므로 2.0.4 deb로 내려도 `97-sandbox.conf`와
  `purecvisor-lxc@.service`가 남는다. 2.0.4 데몬은 컨테이너를 직접 띄우므로 `97-sandbox.conf`가 남아 있으면 그 필터가
  컨테이너에 상속된다. 두 파일을 지우고 `systemctl daemon-reload` 뒤 데몬을 재시작한다.

## 2.0.4 보안 수정 — 2026-11-08

2.0.3의 시작 볼륨 읽기 전용 결함을 고친 보안 패치다. 새 기능은 없으며 데이터 형식과 설정 파일 형식, RPC·REST API는
그대로다. 결함은 2.0.3 이하의 공개 릴리스에 모두 있으므로 업그레이드를 권장한다.

### 시작 볼륨 읽기 전용

- 읽기 전용으로 붙인 컨테이너 볼륨이 컨테이너 안에서 읽기 전용 약속을 지키지 못할 수 있던 결함을 고쳤다. 이제 데몬은
  컨테이너를 시작할 때 각 볼륨 원본을 직접 확인한 뒤 검사한 지점만 컨테이너에 넘기므로, 읽기 전용으로 붙인 볼륨은
  컨테이너 안에서 읽기 전용으로 유지된다.
- 볼륨이 있는 컨테이너는 purecvisor를 거쳐 시작해야 한다. 데몬 밖에서 `lxc-start`로 직접 켜거나 옛 방식으로 켜려 하면
  시작이 거부된다.

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.0.4_amd64.deb`로 설치한 뒤 `sudo systemctl restart purecvisorsd`로 실행
  중인 데몬을 새 바이너리로 바꾼다. 기존 `daemon.conf`와 데이터는 보존된다.
- 볼륨을 쓰는 컨테이너가 반영 전에 시작해 실행 중이면 옛 방식으로 돌고 있다. 한 번 정지했다가 다시 시작하면 새 동작이
  적용된다.
- 웹 UI 정적 자산의 버전 표기가 `2.0.4`로 바뀐다. 업그레이드 뒤 브라우저를 새로고침해 새 UI를 받는다.

## 2.0.3 보안 수정 — 2026-10-25

2.0.2의 컨테이너 명령 실행 결함을 고친 보안 패치다. 새 기능은 없으며 데이터 형식과 설정 파일 형식은 그대로다.
API에는 아래 "응답 변경"의 하위 호환 필드만 더해진다. 결함은 2.0.2 이하의 공개 릴리스에 모두 있으므로
업그레이드를 권장한다.

### 컨테이너 명령 실행

- 컨테이너 안에서 실행하는 명령(`container.exec`, `container.nic.list`·`nic.attach`·`nic.detach`,
  `container.set_bandwidth`, 헬스 프로브와 자동 재시작)이 끝나지 않으면 데몬의 요청 처리가 멈출 수 있던 결함을
  고쳤다. 네 컨테이너 네트워크 RPC와 헬스 프로브는 워커에서 실행되고, 모든 실행에 시간·출력 상한이 있으며,
  상한을 넘기면 명령의 프로세스 그룹 전체를 종료하고 회수한다. 데몬이 종료를 시작하면 진행 중인 실행을
  기다리지 않고 정리한다.
- 데몬이 띄우는 자식 프로세스와 컨테이너 안에서 실행되는 명령이 데몬 환경 변수를 그대로 물려받던 결함을
  고쳤다. 자식 프로세스는 허용 목록의 환경 키만 받고, 컨테이너 안 실행은 환경을 비운 뒤 고정 `PATH`로 시작한다.
- 컨테이너 안 실행은 셸 문자열을 조립하지 않고 인자 목록으로만 실행한다. `container.exec`의 RPC 계약
  (컨테이너 안 `/bin/sh -c <cmd>`)은 그대로다.
- 상한: `container.exec` 60초·출력 4 MiB, `nic.list`의 IP 조회 3초, `nic.detach`의 실행 중 제거 5초,
  `set_bandwidth`의 컨테이너 안 설정 5초, 실행 중 `nic.attach` 배선 전체 6초(조회·변경 출력은 64 KiB).
  헬스 프로브는 동시에 최대 4개를 실행하고 프로브 `timeout_sec`는 [1, 30]으로 제한한다. 클라이언트 대기도
  맞췄다 — REST·CLI의 `container.exec`는 65초, 웹 UI 터미널은 70초(UI의 자동 조회는 기본 12초).
- 실행 중 컨테이너의 `nic.attach` 배선은 컨테이너 init 프로세스의 네트워크 네임스페이스를 쓰는 단계별 명령으로
  바꿨다. 배선을 확인하지 못하면 성공으로 답하지 않는다.

### 응답 변경(하위 호환)

- `container.nic.list` 원소에 `ipv4_unavailable`(bool)을 항상 더한다. 컨테이너가 실행 중인데 IP를 시간 안에
  조회하지 못하면 `true`이고 `ipv4`는 빈 문자열이다.
- `container.nic.detach` 응답에 `warning`이 붙을 수 있다. 설정에서는 제거됐지만 실행 중 인터페이스 제거 명령이
  0이 아닌 값으로 끝난 경우다.
- 실행 중 배선·제거를 확인하지 못하면 −32000 `config saved; live wiring not confirmed: <단계>: <원인>`·
  `config removed; live interface removal not confirmed: <원인>`으로 답한다. `nic.attach`·`nic.detach`·
  `set_bandwidth`는 같은 컨테이너에 다른 변경 작업(시작 등)이 진행 중이면 −32603 잠금 오류
  (`VM '<name>' is already locked (op: …, pid: …)`, 원문이 없으면 `Container is busy`)로 답한다.
- `container.exec`는 상한 초과뿐 아니라 프로세스 생성 실패·시그널 종료도 `exec failed (timeout or error): …`로
  답한다. 오류 코드와 응답 필드는 그대로다.

### 시험

- 상한 실행·자식 환경 허용 목록·컨테이너 네임스페이스 실행·헬스 순찰 단위 시험(`/spawn_launcher`,
  `/lxc_ns_exec`, `/container_health`)과 서버·클라이언트 상한 정렬 계약 시험
  `tests/test_container_exec_bounds_contract.py`를 더했다. 계약 시험은 기존 `check-all` 42개 게이트 안에서
  실행된다.

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.0.3_amd64.deb`로 설치한 뒤 `sudo systemctl restart purecvisorsd`로
  실행 중인 데몬을 새 바이너리로 바꾼다. 기존 `daemon.conf`와 데이터는 보존된다.
- 데몬이 띄우는 자식 프로세스(`virsh`·`zfs`·`ip`·`lxc-*` 등)는 **허용 목록 환경만** 받는다: `USER`, `TZ`,
  `TMPDIR`, `LIBVIRT_DEFAULT_URI`, `LIBVIRT_LOG_OUTPUTS`, `LIBVIRT_LOG_FILTERS`, `ZFS_MODULE_TIMEOUT`,
  `http_proxy`·`https_proxy`·`no_proxy`(대문자 포함), `SSL_CERT_FILE`, `SSL_CERT_DIR`, `CURL_CA_BUNDLE`.
  `LC_*`는 전달되지 않으며(자식 로캘은 `LANG=C.UTF-8`), `PATH`는 `/usr/sbin:/usr/bin:/sbin:/bin`, `HOME`은
  `/root`로 고정된다. 데몬 환경(systemd 드롭인 등)으로 자식 도구에 값을 넘기던 설정이 있으면 확인한다.
- `container.exec`는 60초 안에 끝나야 한다. 넘으면 명령과 그 하위 프로세스가 종료되고 오류로 답한다.
- exec 헬스 프로브도 `timeout_sec`(기본 5초, [1, 30]으로 제한) 안에 끝나야 성공이다. 이전에는 exec 프로브에
  상한이 없었고 tcp 프로브는 1초 고정이었다. 5초 넘게 걸리는 exec 점검을 `auto_restart`와 함께 쓰고 있었다면
  `timeout_sec`을 늘려 다시 등록한다(`pcvctl container health-set`에는 `--timeout` 옵션이 없으므로 RPC·REST로
  지정한다).
- 헬스 자동 재시작 도중 데몬이 종료 중이면 정지 뒤 시작을 건너뛰어 컨테이너가 정지 상태로 남는다. 데몬을 다시
  올린 뒤 직접 시작한다.
- 웹 UI 정적 자산의 버전 표기가 `2.0.3`으로 바뀐다. 업그레이드 뒤 브라우저를 새로고침해 새 UI를 받는다.

## 2.0.2 보안 수정 — 2026-10-16

2.0.1의 REST 요청 처리 결함 두 건을 고친 보안 패치다. 새 기능은 없으며 데이터 형식, 설정 파일
형식과 API 응답은 그대로다. 두 결함은 2.0.1 이하의 공개 릴리스에 모두 있으므로 업그레이드를 권장한다.

### REST

- 인증 없는 preflight 요청이 데몬을 종료시킬 수 있던 결함을 고쳤다. 요청 처리 함수가 끝에서 해제하는
  값을 함수 시작에서 모두 초기화해, 인증 전 단계에서 끝나는 요청도 초기화되지 않은 값을 해제하지 않는다.
- 인증된 요청의 경로 처리에서 경로 조각 배열을 길이 확인 없이 읽어 배열 경계 밖을 읽던 결함을 고쳤다.
  조각 수를 먼저 센 뒤 있는 조각만 읽는다. 라우팅과 응답은 바뀌지 않는다.
- 인증 실패(401) 등 일찍 끝나는 응답 경로가 요청 ID와 trace 정보를 해제하지 않아 요청마다 메모리가
  조금씩 새던 문제를 고쳤다. 응답 코드·헤더·본문은 그대로다.

### 시험

- 두 결함의 재발을 막는 소스 계약 시험 `tests/test_rest_cleanup_init_contract.py`와
  `tests/test_rest_segs_bounds_contract.py`를 추가했다. 기존 `check-all` 42개 게이트 안에서 실행된다.

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.0.2_amd64.deb`로 설치한 뒤 `sudo systemctl restart purecvisorsd`로
  실행 중인 데몬을 새 바이너리로 바꾼다. 기존 `daemon.conf`와 데이터는 보존된다.

## 2.0.1 보안 수정 — 2026-10-11

2.0.0의 권한 판정·네트워크 게시·세션 처리 결함을 고친 보안 패치다. 새 기능은 없으며
데이터 형식과 설정 파일 형식은 그대로다.

### 권한과 인증

- REST `POST /api/v1/rpc`의 권한 판정이 요청 본문에서 처음 찾은 `"method"` 문자열이 아니라
  실제로 실행되는 최상위 `method`로 이뤄진다. `params` 안에 다른 `method` 값을 넣어 낮은 권한으로
  관리 작업을 실행할 수 있던 결함을 막는다. `method`가 없으면 400 `Missing method field`,
  문자열이 아니거나 비어 있으면 400 `Malformed method field`다.
- dispatcher 정책표에 없는 RPC는 ADMIN만 실행한다(기본 거부). 이전 기본값은 VIEWER였다.
  정책 행이 없던 기존 RPC 72개는 REST 앞단과 같은 등급으로 명시해 웹 화면 권한은 바뀌지 않는다.
- 소유자 검사를 받는 VM 요청에서 `name`·`vm_id`·`vm_name`·`vm`(복제는 `source` 포함)이 서로 다른
  VM을 가리키거나 문자열이 아니면 역할과 무관하게 `-32602`로 거부하고 audit에 실패로 남긴다.
  자기 VM으로 소유자 확인을 받고 다른 VM을 조작할 수 있던 경로를 막는다.
- WebSocket 이벤트 방송을 인증을 마친 연결로 한정했다. 토큰 없이 접속한 연결이 인증 대기 시간
  동안 VM·작업 이벤트를 받던 문제를 고쳤다.
- 웹 UI 로그아웃이 서버 로그아웃(`POST /api/v1/auth/logout`)을 호출해 그 사용자의 refresh 세션을
  폐기하고 현재 access token을 무효화한다. 로그아웃·세션 만료 때 WebSocket 재연결 예약과 열린
  대화상자, 이전 사용자 정보도 함께 정리한다.

### 네트워크

- Local VPC 서비스 게시(DNAT)를 호스트 자신의 주소로 향하고 관리 대상이 아닌 인터페이스로 들어온
  트래픽으로 한정했다. 다른 목적지로 가는 트래픽이 게시 대상으로 넘어가지 않으며, 게시 forward
  허용은 cross-VPC 차단 뒤에 평가된다.
- security group DB 파일과 WAL·SHM 파일 권한을 0600으로 맞춘다.

### VM·컨테이너·저장소

- 컨테이너 RPC의 문자열 인자를 타입까지 확인한다. 잘못된 타입 값 하나로 데몬이 종료되던 결함을
  고쳤다. 볼륨 경로와 환경 변수 값에 개행 등 제어문자를 넣어 LXC 설정 줄을 추가할 수 없다.
- REST 컨테이너 볼륨 분리가 컨테이너 안 경로(`DELETE /containers/{name}/volumes/{path}` 또는 본문의
  `container_path`)로 동작한다.
- `container.set_bandwidth`는 실제 적용에 실패하면 성공으로 응답하지 않고 사유를 오류로 돌려준다.
- `rootless=true`를 명시했는데 `/etc/subuid`·`/etc/subgid` 범위가 없으면 privileged 컨테이너로
  바꿔 만들지 않고 생성을 거부한다.
- 디스크 크기 변경은 지정한 대상 디스크(기본 `vda`)의 실제 저장소에 적용되고, 현재보다 작은
  크기는 거부한다. 웹 UI는 서버가 읽는 `new_size_gb`·`target` 키를 보낸다.
- 스냅샷 롤백은 스냅샷이 있는지 먼저 확인한 뒤에만 VM 전원을 제어한다. 롤백이 실패하면 원래 켜져
  있던 VM을 다시 시작하고, 모든 결과를 audit에 남긴다.
- 같은 이름의 OVA 가져오기와 VM 생성·삭제가 겹치지 않도록 이름 잠금을 걸고 `pool` 값을 검증한다.
- VM IP의 ARP 조회를 외부 명령 실행 대신 `/proc/net/arp` 직접 읽기로 바꿨다.

### 로그·패키지·배포

- `audit.log`가 회전된 뒤 `systemctl reload purecvisorsd`(SIGHUP)에서 새 파일을 다시 연다.
  deb가 logrotate 설정(`/etc/logrotate.d/purecvisor`)과 coredump 제한 drop-in을 conffile로 설치한다.
- deb에 라이선스(`/usr/share/doc/purecvisor-single/copyright`)와 제3자 고지
  (`THIRD_PARTY_NOTICES.md`)를 포함하고 설치 파일 권한을 정규화한다.
- 예시 nginx 설정의 요청 본문 상한을 2MB로 낮췄다. 데몬의 REST 본문 상한은 1MB다.
- `scripts/deploy.sh`는 원격 반영에 무작위 이름의 0700 임시 디렉터리를 쓰고, 설치한 UI 파일을
  root 소유·고정 권한으로 맞추며, UI 모듈 설치 인자 순서 오류를 고쳤다.
- `make clean`은 `dist/`에서 이 Makefile이 만드는 deb 산출물만 지운다.

### 웹 UI

- VM 목록 조회가 실패하면 빈 목록 대신 오류와 직전 목록을 보여 준다.
- VM 생성은 접수와 완료를 구분해 알리고, 작업이 실패하면 완료로 표시하지 않는다.
- CD/DVD 찾아보기에서 ISO를 고르면 경로가 입력된다. 데몬 설정 화면은 서버 값을 엔티티 문자열로
  바꾸지 않는다. VNC 도구 버튼 설명이 원문으로 보인다.

### 시험

- 시험 실행이 운영 감사 로그·security group DB 등 운영 경로에 쓰지 않도록 격리하고, 이를 검사하는
  게이트를 추가했다. 새 검사는 기존 `check-all` 42개 게이트 안에서 실행된다.

### 업그레이드 시 확인할 점

- `sudo apt install ./purecvisor-single_2.0.1_amd64.deb`로 2.0.0 위에 설치한다. 기존 `daemon.conf`는 보존된다.
- REST를 거치지 않는 gRPC 경로의 `audit.search`·`daemon.version`은 ADMIN role이 필요하다.
  정책 행이 없는 플러그인 메서드도 ADMIN 전용이다.
- 서로 다른 VM을 가리키는 별칭 키를 함께 보내는 외부 스크립트는 `-32602`를 받는다.
- 로그아웃하면 같은 계정의 다른 브라우저도 access token 만료 뒤 다시 로그인해야 한다.

## 2.0.0 소스 갱신 — 2026-10-08

- AWS 수동 Import/Export·Near-Live·전용 작업 API/UI/CLI와 S3 백업 제거.
- 공통 Job 접수·결과 영속화, QGA 오류 수명, Trace 자식 회수, VNC callback 수명 보강.
- VM 시작 hugepage 사전 검사·절전 복귀, OVA 디스크/크기 판독, 부팅 초기 자가 치유 rate 시정.
- 기존 공개 독립 이력과 로컬 VM·디스크·과거 DB 보존. 태그/바이너리 패키지는 재발행하지 않음.


버전 문자열의 단일 소스는 `include/purecvisor/version.h`의
`PCV_PRODUCT_VERSION`입니다.

## 2026-10-02 개발 main 소스 정합화

- 공개 제품 로직을 개발 main의 공개 허용 범위와 맞추고 자체 소스 주석·소스맵 제외 정책을 재검증했다.
- 개발 main에 없는 공개 전용 LXC Btrfs, 저장소 identity 확장과 관련 Job·시험 확장을 제외했다. 현재 LXC는 ZFS 전용이다.
- 기존 NVRAM 삭제·롤백 보호와 첫 알림 쿨다운 시정, 내부 Monitoring 제외 및 공개 검사 적응을 유지했다.
- 미병합 ISO·Windows·UI 후속 브랜치는 포함하지 않았다. 실행 중 서비스·운영 컨테이너·데이터는 변경하지 않았다.
- 과거 Btrfs 소스·ADR·지정 실기 기록은 보존하며 현재 지원 계약과 구분한다. 새 버전이나 태그는 발급하지 않았다.

## 2026-09-16 선택형 LXC Btrfs와 공개 문서 현행화

- 공개 소스 `e028ef2`부터 `[container] storage_backend=btrfs`를 명시해 ZFS 없이
  privileged LXC를 생성·시작·정지·삭제하고, 정지 상태에서 CoW 복제·스냅샷·복원할 수 있다.
- 기존 기본값은 ZFS다. 컨테이너별 실제 저장소 식별자를 대조하고, Btrfs rootfs 복원 시
  현재 설정·소유자·이미지 메타데이터를 보존한다. 기본값 변경은 저장소 이동이 아니다.
- 컨테이너 비동기 작업을 영구 Job ID와 실제 완료 결과로 추적하고, snapshot 완료 audit의
  요청자·대상·성공/실패를 보존한다. LXC 7의 cgroup v2 CPU 가중치 설정을 반영했다.
- 지정 Arch/Btrfs 호스트에서 실제 API·게스트 부팅·파일 복원·거부·복구 상태·완료 통지와
  정리를 검증했다. 범위와 미검증 조건은 [API 검증 인계](docs/operations/2026-09-16-lxc-btrfs-api-validation.md)를 따른다.
- README·공개 가이드·내장 도움말·DB 설명·검증 정책·공개 경계·사이트 운영 문서를
  같은 소스 기준으로 맞췄다. 초기 `2.0.0` 태그는 ZFS 전용이며 버전·새 태그는 발급하지 않았다.

## 2026-09-16 UEFI VM 삭제 NVRAM 오류 수정

- Ubuntu·Arch 공통 `vm.delete` 경로의 NVRAM 처리 옵션 누락을 수정했다.
- 디스크 삭제가 성공할 때까지 NVRAM을 보존해 저장소 실패 후 XML 복원 시 UEFI 설정을 유지한다.
- XML과 NVRAM 저장 형식이 불명확한 경우 삭제 전에 거부하고, 마지막 NVRAM 정리 실패를 audit `fail`로 기록한다.
- 실제 worker 회귀를 `make test`에 연결하고 기본 AppArmor 프로필에 표준 NVRAM 경로 정리 권한을 추가했다.
- 제품 버전 문자열은 `2.0.0`을 유지한다. 검증 범위와 적용 상태는 [운영 인계](docs/operations/2026-09-16-vm-delete-nvram-handoff.md)에 기록한다.

## 2026-09-15 공개 소스·GPU 테스트 영상·문서 현행화

- 호스트 CPU·메모리 self-healing의 첫 발동 여부를 분리해 부팅 후 600초 이내의 첫 알림이
  쿨다운에 막히지 않도록 수정했다. 재알림 간격과 정책별 독립성은 유지한다.
- Single Edge 이벤트·명령 연결과 공개 소스맵 부재의 반사실 검사를 `check-all`·`dev-check`에
  연결했다. 공개 `check-all`은 40개 계약 게이트다.
- [`22d6912`](https://github.com/HardcoreMonk/purecvisor/commit/22d6912fe5ee951cbc6c46e0da23e8f7971427a8)
  공개 소스 검증: C 1,479 PASS·14 SKIP, audit startup 5 PASS, UI 512 PASS·0 SKIP.
  전체 감사와 지원 환경 인증은 별도 미완료 상태다.
- 랜딩에 RTX 3070 Ti·Windows 11 GPU Passthrough 124초 영상을 추가했다.
  기존 네트워크 원본 15편을 유지하며 4개 기능·16편을 제공한다.
- 운영 가이드와 제품 내장 도움말의 로컬 HTTP 기본값을 `127.0.0.1:8080`으로 맞추고,
  현재 검증 명령·공개 문서 인덱스·검증 기록·사이트 갱신 날짜를 정리했다.
- 공개 제품 버전은 `2.0.0`을 유지한다.

## 2026-09-08 랜딩 기능 검증 원본 영상

- 편집 영상 6편을 검증 당시 MP4 15편과 촬영 WebM 원본으로 교체했습니다.
- Local VPC·OVN·VXLAN의 생성·VM 연결·통신·차단·복구·정리 과정을 전체 화면으로
  제공하고 각 장면에 한국어·영어 목적과 결과 설명을 추가했습니다.
- 기존 단일 player와 지연 재생을 유지하고 원본 링크·1440×900 화면·파일 hash를 검증했습니다.

## 2026-08-31 공개 네트워크·GitHub Pages 현행화

- 읽기 전용 host network baseline RPC·REST·Web UI를 추가하고 OVN·Local VPC 작업 전에
  관리 interface, route, Linux bridge, OVS와 tenant CIDR을 확인하도록 문서를 맞췄습니다.
- 등록된 generic OVN 공개 표면을 정확한 18개 RPC로 고정하고, switch-owned DHCP 자동
  정리, 인증 REST ACL/NAT filter와 canonical `-32602` 계약을 반영했습니다.
- 완결되지 않은 OVN/NFV Load Balancer와 production caller가 없는 VM 자동 포트 helper를
  사용자 기능·도움말·API 표면에서 제거했습니다.
- 공개 GUIDE, 릴리스 경계, 검증 정책, 기능 시나리오와 Pages Networking 장을 같은 계약으로
  동기화하고 범위 밖 멀티 제어면 참고 장은 발행 목록에서 제거했습니다.
- 공개 source에 실제 포함된 SQLite 9개 DB 경계는 유지하며 다른 내부 배포판의 저장소 수와
  혼용하지 않습니다.

## 2.0.0

PureCVisor Single Edge의 첫 독립 공개 릴리스입니다.

### 주요 기능

- C23 기반 단일 프로세스 데몬과 GMainLoop/GTask 비동기 실행 구조
- KVM 가상 머신과 LXC 컨테이너 수명주기 관리
- ZFS·파일 기반 스토리지와 백업·복원·스냅샷 관리
- Linux bridge, Open vSwitch, Local VPC 네트워크 관리
- JSON-RPC CLI, REST API, WebSocket 이벤트, Web UI
- JWT 인증, RBAC, 감사 로그, 보안 정책과 운영 상태 점검
- Prometheus 메트릭, 경보, 로그, 자가치유·운영 자동화 기능
- Debian 패키징, systemd, AppArmor, 배포·검증 스크립트

### 공개 소스 정책

- 공개 저장소는 Single Edge 제품 범위만 포함합니다.
- 자체 소스의 설명 주석과 docstring은 제거했습니다.
- Web UI 소스맵과 비공개 운영 기록은 포함하지 않습니다.
- 제3자 구성요소의 라이선스 고지와 저작권 표시는 유지합니다.

자세한 범위와 검증 방법은 `docs/PUBLIC_RELEASE_BOUNDARY.md`,
`docs/PUBLIC_SOURCE_POLICY.md`, `docs/DEVELOPMENT_VERIFICATION_POLICY.md`를
참조하십시오.
