# Single Edge 공개 릴리스 경계

> **현재 범위(2026-10-08):** AWS 수동 이관·S3 백업을 제거했다. OVA·로컬 백업·일반 VM/Job을 유지한다. 과거 Cloud 기능 검증은 역사 기록이며 현재 지원 절차가 아니다. [현재 공개 인계](operations/2026-10-08-public-source-refresh-handoff.md)를 따른다.

> **2026-10-02 소스 기준:** 공개 제품 로직을 개발 main에 맞췄다. NVRAM·첫 알림 쿨다운 시정은 유지하며 LXC는 ZFS 전용이다. 공개 전용 Btrfs와 개발 main 미병합 후속 브랜치는 포함하지 않는다. [정합화 인계](operations/2026-10-02-public-main-sync-handoff.md)에서 이번 검증을 구분한다.


> **대상:** `purecvisor-single`
> **현행화 기준:** 2026-09-15
> **판정 목적:** 소스 공개 전에 Single Edge 공개 범위 밖 기능이 산출물, 소스, 문서에서 기능 절차로 노출되지 않는지 확인한다.

> **2026-12-13 현황:** 공개 `2.2.3`은 2.2.2 뒤 공개 main에 더한 OVS 브리지·컨테이너 읽기·복제 대상·OVS 전역 키의 소유 판정 좁힘과, 재부팅 뒤 회선 없이 떠 있는 격리(tenant-overlay) VM의 부팅 때 정지 같은 보안·데이터 보호·안정성 시정을 릴리스 자산에 담은 릴리스다. 게시 전 공개 계약 게이트 48개, release·debug C 단위 시험, 브라우저 UI 시험을 확인했다. 전체 감사·지원 환경 인증은 여전히 미완료다.
>
> **2026-12-09 현황:** 공개 `2.2.2`은 `2.2.1` 위에 2.2.1 뒤 공개 main의 VM 구성 변경 이력·DPDK VM 단위 PMD 정렬과, 남의 객체를 지우거나 덮어쓰던 호출의 거절·컨테이너 환경 변수 조회의 ADMIN 전용화·REST 본문 상한의 조기 적용·VNC 인증 전 연결 한도 같은 보안·데이터 보호 시정을 더한 릴리스다. 게시 전 공개 계약 게이트 48개, release·debug C 단위 시험, 브라우저 UI 시험을 확인했다. 전체 감사·지원 환경 인증은 여전히 미완료다.
>
> **2026-11-18 현황:** 공개 `2.2.1`은 `2.2.0` 위에 VM 진단·ADMIN이 아닌 계정의 VM 읽기 범위와 소유자 이관·사용자와 API 키 이름 규칙·부팅 뒤 PCV 관리 브리지 VM 보완 시작·플러그인 API 내보내기를 더한 기능 릴리스다. 게시 전 공개 계약 게이트 48개, release·debug C 단위 시험, 브라우저 UI 시험, 패키지·격리 Ubuntu lifecycle과 개발 호스트 실제 업그레이드를 확인했다. 전체 감사·지원 환경 인증은 여전히 미완료다.
>
> **2026-11-11 현황:** 공개 `2.2.0`은 `2.1.0` 위에 호스트 장치 화면과 조회·USB 장치 영구 할당·Windows 게스트 명령 실행을 더한 기능 릴리스다. 게시 전 공개 계약 게이트 47개, release·debug C 단위 시험, 브라우저 UI 시험, 패키지·격리 Ubuntu lifecycle과 개발 호스트 실제 업그레이드를 확인했다. 전체 감사·지원 환경 인증은 여전히 미완료다.
>
> **2026-11-09 현황:** 공개 `2.1.0`(`cca325c`)은 `2.0.4` 위에 Single Edge 기능을 반영한 기능 릴리스다. 게시 전 공개 계약 게이트 47개, release·debug C 단위 시험, 브라우저 UI 시험, 패키지·격리 Ubuntu lifecycle과 개발 호스트 실제 업그레이드를 확인했다. 전체 감사·지원 환경 인증은 여전히 미완료다. [가이드의 공개 현황](GUIDE.md#228-2026-09-15-공개-소스문서-현황)에서 소스 회차, 문서·영상 게시와 잔여 검증을 구분한다.

---

## 1. 기본 판정

`purecvisor-single`은 Linux/KVM 기반 Single Edge 공개판이다. 이 리포에서 유지하는 기능은 단일 노드 하이퍼바이저 운영, 로컬 VM/컨테이너/스토리지/네트워크/백업/인증/UI 기능으로 제한한다.

범위 밖 기능은 이 리포에서 출시 판정을 내리지 않는다. 별도 상용판과 비공개판의 출시 판정은 해당 독립 리포에서 수행해야 한다.

`https://purecvisor.example.com`과 `https://purecvisor-compat.example.com`은 문서용 예시 주소다. 실제 제품 노드의 관리 주소와 인증서는 설치 환경에서 정한다. 기본 외부 API는 HTTPS 443, 평문 HTTP 기본값은 `127.0.0.1:8080`의 로컬 점검 경로다. 선택형 NGINX 모드는 공개 가이드의 TLS 종료 계약을 따른다.

공개 문서 URL은 `https://purecvisor.site`이며 public `HardcoreMonk/purecvisor` 저장소의
Astro·Starlight GitHub Pages artifact가 소유한다. 이 domain은 제품 daemon·Web UI runtime
endpoint가 아니며 문서 build와 운영 기준은 [PUBLIC_DOCUMENTATION_SITE.md](PUBLIC_DOCUMENTATION_SITE.md)를
따른다.

---

## 2. Single Edge 허용 표면

- 빌드 타깃: `make single`, `make test`, `make release`
- 데몬: `purecvisorsd`
- 실행 모델: 단일 프로세스 + `GMainLoop`
- REST/UDS: 단일 노드 API와 JSON-RPC
- 네트워크: 기존 저수준 bridge/OVS/OVN 표면, 물리 bridge의 `dedicated`/`shared` 업링크와
  단일 호스트 안의 tenant별 Local VPC. physical `dedicated`는 호스트 L3가 없는 전용
  Ethernet만 Linux bridge port로 사용하고, `shared`는 물리 NIC의 host L3를 유지한 채
  internal bridge·veth portal·TC-BPF로 VM의 독립 MAC을 upstream LAN에 연결한다. 최초 공개
  범위는 untagged wired Ethernet과 물리 NIC당 shared bridge 하나이며 Wi-Fi, bond/team,
  VLAN upper·trunk, EAPOL과 다중 shared bridge는 제외한다.
  Local VPC 공개 범위는 Linux bridge 기반 다중 IPv4 subnet, `nat`/`isolated`, 정지 VM
  attachment, attachment 기반 제한형 Service Publish까지다. 일반 로컬 `ovn.*` RPC/CLI와
  `/api/v1/ovn/*`는 허용하지만 외부 공개 OVN 데모 서비스는 포함하지 않는다. generic OVN
  공개 inventory는 정확히 18개 RPC이며 host network baseline 선행 조회, switch-owned DHCP
  자동 정리, 인증 REST ACL/NAT 대상 filter와 canonical `-32602` 거부를 포함한다. 완전한
  CRUD가 아니므로 ACL/NAT/DHCP/tenant의 미등록 역동작, router port 제거, production caller가
  없는 VM 자동 포트 내부 helper와 OVN/NFV Load Balancer를 사용자 기능으로 안내하지 않는다.
  선택형 OVN Local VPC 코드는 Single Edge 후보로 포함할 수 있으나, 부팅 KVM·Linux/OVN
  공존·host와 controller reboot·전 단계 fault injection gate 전에는 공개 지원 절차나 기본
  backend로 표시하지 않는다. 후보 구현의 packet·schema migration·최소 수명주기·cleanup
  검증은 `Implemented` 근거이며, generic OVN `NET-OVN-01~07`의 `LIVE-PASS`가 이 잔여 gate를
  대신하지 않는다.
- VM 구성 관측: ADMIN read-only `vm.inspect`(UUID 지정, `configuration_view=inactive-redacted`)는
  Single Edge 공통 조회 계약이다. 이름 fallback·VM 변경·HCP project/connection/Plan·migration·source
  보호는 포함하지 않는다.
- 호스트 장치: VIEWER read-only `host.device.list`(REST `GET /api/v1/host/devices`, `pcvctl host devices`)는 이 호스트의
  GPU·USB·블루투스 장치와 VM 할당을 sysfs와 libvirt 정의에서 읽는 단일 노드 조회다. 할당·해제는 기존 `vm.usb.attach`·`detach`와
  `device.gpu.attach`·`detach`를 그대로 쓰며, 비ADMIN에게는 자기 테넌트에 허용된 장치와 자기 VM 이름만 보인다.
- UI: Single Edge 메뉴, Single Edge endpoint registry, `운영 > 이벤트 센터` 같은 단일 노드 운영 triage 화면
- 운영 스크립트: 로컬 단일 노드 설치와 선택적 원격 단일 노드 배포
- 실패 가드: `make multi`는 잘못된 에디션 빌드를 차단하기 위해 exit code `2`로 실패해야 한다.

---

## 3. 공개판 금지 표면

다음 항목은 `purecvisor-single` 공개판에 기능 구현 또는 사용자 절차로 포함되면 안 된다.

- Multi Edge 전용 데몬명: `purecvisormd`
- Multi 빌드 권장 또는 성공 경로: `make multi`, `EDITION=multi`
- 클러스터 구현 파일: `src/modules/cluster/`, `src/modules/dispatcher/handler_cluster.*`
- 라이브 마이그레이션 구현 파일: `src/modules/virt/vm_migrate.*`
- Multi overlay 자동화 파일: `ovn_multi_auto.c`, `ovs_overlay_multi_auto.c`
- UI 클러스터 모듈: `ui/modules/cluster.js`
- 공개 산출물의 Multi/Cluster RPC 표식: `vm.migrate`, `cluster.*`, `federation.site.*`
- Local VPC의 다중 노드 router, VPC peering, transit gateway, floating IP pool, live VM
  attachment, Network Flow/IPFIX collector와 사용량 과금 파이프라인
- 완결된 create/attach/list/delete와 packet 검증이 없는 OVN/NFV Load Balancer 사용자 절차,
  production caller가 없는 VM 자동 포트 내부 helper를 공개 VM 수명주기로 안내하는 문구
- physical bridge의 Wi-Fi MAC proxy, host L3 자동 bridge migration, bond/team·VLAN trunk,
  EAPOL 중계와 물리 NIC 하나의 다중 shared bridge
- 종료된 공개 OVN 데모 표면: `/api/v1/demo/ovn-ovs/health`, `demo.purecvisor.example.com`,
  `/ovn-visual/`, `pcv-demo-*`·`ovn-demo-*` 고정 자산과 데모 전용 시각 자료

예외:

- `Makefile`의 `multi` 실패 가드처럼 금지 표면을 차단하기 위한 문구는 허용한다.
- ADR과 독립 리포 생성 배경 문서의 역사 기록은 허용하되, 현재 운영 절차로 읽히지 않도록 [ADR_INDEX.md](ADR_INDEX.md)나 해당 문서 상단에서 상태를 분명히 표시해야 한다.
- `capabilities.cluster=false`처럼 Single Edge 상태 판정을 위해 필요한 필드명은 허용한다.

---

## 4. 필수 검증

공개 릴리스 직전에는 최소한 다음을 통과해야 한다.

```bash
make clean
make single
PCV_NO_DEPLOY=1 scripts/bundle-ui.sh
python3 scripts/check_ui_bundle_fresh.py
node --check ui/app.bundle.js
python3 scripts/check_xss.py
python3 scripts/check_design_md.py
tests/integration/test_single_ovn_ovs_layout.sh
tests/integration/test_single_ui_surface.sh
tests/integration/test_single_backend_build_boundaries.sh
tests/integration/test_ovn_sdn.sh
cd site && npm run check
```

generic OVN 변경은 dispatcher의 등록 메서드가 정확히 18개인지, switch 생성 명령에 subnet을
섞지 않는지, host baseline endpoint, DHCP ownership cleanup, ACL/NAT REST query 전달과 누락
filter의 `-32602`, 미완성 Load Balancer·VM 자동 포트 helper의 비노출을 함께 확인한다.

physical shared bridge controller, TC-BPF classifier, portal, desired state 또는 VM bridge NIC
연결을 바꾼 릴리스는 추가로 다음을 통과해야 한다.

```bash
make bpf test_runner
sudo env PCV_SHARED_BRIDGE_LIVE=1 \
  ./test_runner -p /network/shared_bridge_packet_path --verbose
```

실노드 배포에서는 생성 전후 물리 NIC의 master·주소·route·DNS·MAC·MTU 불변, upstream
다중 source MAC 허용과 삭제·daemon restart 수렴을 기록한다. 실제 KVM VM과 host reboot
증거가 없으면 기능을 `Verified`로 표시하지 않는다.

`tests/integration/test_single_ui_surface.sh`는 일반 OVN 관리 화면이 남아 있는지와 동시에
종료된 공개 OVN 데모 endpoint·도메인·고정 자산·전용 SVG가 다시 들어오지 않는지를
반사실 단언한다.

산출물에는 다음 문자열이 없어야 한다.

```bash
strings bin/purecvisorsd | rg 'purecvisormd|make multi|vm\.migrate|cluster\.|federation\.site'
strings bin/pcvctl       | rg 'purecvisormd|make multi|vm\.migrate|cluster\.|federation\.site'
```

위 명령은 매칭이 없어 `rg` exit code `1`을 반환해야 정상이다. 단, 문서 검증에서는 이 파일과 [ADR_INDEX.md](ADR_INDEX.md)의 경계 설명 문구는 예외로 취급한다.

---

## 5. `/health` 판정 기준

Single Edge `/api/v1/health`는 다음을 만족해야 한다.

- `service`: `purecvisorsd`
- `capabilities.cluster`: `false`
- 레거시 `[cluster]` 설정이 남아 있어도 Single Edge capability가 `true`로 바뀌지 않음

---

## 6. 문서 판정 기준

공개 문서는 Single Edge 사용자가 그대로 따라 할 수 있어야 한다.

- 설치와 실행 예시는 `purecvisorsd` 기준으로 작성한다.
- 범위 밖 기능은 구현 방법이 아니라 “Single Edge 공개판 제외 범위”로만 언급한다.
- 클러스터 HA, 페더레이션, 라이브 마이그레이션 절차는 Single Edge 공개 문서의 기능 장으로 작성하지 않는다.
- `docs/GUIDE.md`와 `ui/guide-content.md`는 같은 기능 표면을 설명해야 한다.
- `README.md`는 빠른 시작과 경계 요약만 담고 상세 운영 절차는 `docs/GUIDE.md`로 연결한다.
- 공개 저장소의 데이터베이스 문서와 아키텍처 SVG는 공개 소스에 실제 포함된 로컬 SQLite
  활성 8개를 기준으로 하며, 다른 내부 배포판의 저장소 수와 혼용하지 않는다.

---

## 7. 공개 저장소 생성 기준

LinkedIn/GitHub 공개용 저장소는 기존 개발 저장소의 `.git` 이력을 그대로 공개하지 않는다.

기본 공개 경로:

1. 공개 입력의 immutable commit 또는 release archive를 확정한다.
2. 민감정보 검색과 공개 범위 검증을 통과한 소스 트리만 추출한다.
3. 설명 주석·docstring·소스맵과 비공개 운영 기록을 제거한다.
4. 추출한 디렉터리에서 `git init` 후 첫 커밋을 만든다.
5. 새 공개 저장소 remote에 push한다.

이 방식은 기존 commit hash, 운영 실기록, 과거 실수, 내부 작업 로그가 공개 저장소 object로 유입되는 일을 차단하기 위한 기준이다. 설명 주석, 소스맵과 공개 제외 자료는 [PUBLIC_SOURCE_POLICY.md](PUBLIC_SOURCE_POLICY.md)에 따라 검사한다.
