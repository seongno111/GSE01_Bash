# 달리기 시작 — 무기를 등 뒤에 메는 전환

2026-11-27 팔 움직임 개정. 전완이 갑자기 뒤집히는 회전을 제거하고, 팔꿈치가 접히는 방향을 연속적으로 이어 줬다. 무기를 감싼 손의 접촉점은 유지하면서 손목 꺾임을 줄였다. 손을 놓은 뒤에는 팔을 몸 바깥으로 빼며 내려오도록 바꾸고 달리기로 복귀하는 구간을 늘렸다. 8개 클립의 이름·전체 길이·등 부착 시점과 공통 Run은 유지한다. `run_enter` 및 손 떼기 구간의 끝은 클립 길이의 **98%**로 갱신했다.

2026-11-26. 무기를 든 자세에서 **들어 올리기 → 어깨 뒤로 넘기기 → 등 고정부에 놓기 → 손 떼기 → 달리기**로 이어지는 키프레임 전환을 제작했다. 장검·지팡이·활·철퇴·도끼·망치·창·단검의 파지와 길이에 맞춘 전환 8개이며, 이후 달리기는 기존 **`HERO_RunBackCarry` 1개**를 공유한다.

![장검 수납과 달리기](previews/longsword_stow_to_run.gif)

[8종 전환 비교](previews/stow_overview.jpg) · [망치 전환](previews/warhammer_stow_to_run.gif) · [활 전환](previews/bow_stow_to_run.gif) · [창 전환](previews/spear_stow_to_run.gif)

## 클립

| 무기 | 전환 클립 | 길이 | 시작 자세 |
|---|---|---:|---|
| 장검 | `HERO_StowToRun_Sword` | 1.10초 | `HERO_Idle` |
| 지팡이 | `HERO_StowToRun_Staff` | 1.20초 | `HERO_Staff_Ready` |
| 활 | `HERO_StowToRun_Bow` | 1.10초 | `HERO_Bow_Ready` |
| 철퇴 | `HERO_StowToRun_Mace` | 1.15초 | `HERO_Mace_Ready` |
| 도끼 | `HERO_StowToRun_Axe` | 1.15초 | `HERO_Axe_Ready` |
| 전투 망치 | `HERO_StowToRun_Hammer` | 1.30초 | `HERO_Hammer_Ready` |
| 창 | `HERO_StowToRun_Spear` | 1.30초 | `HERO_Spear_Guard` |
| 단검 | `HERO_StowToRun_Dagger` | 1.00초 | `HERO_Dagger_Ready` |

모두 120fps·한 번 재생·원점 고정이다. 창은 뒤쪽 자루가 몸통을 지나가지 않는 기존 Guard 자세를 시작점으로 사용한다. 다른 상태에서 시작할 때는 해당 시작 자세로 블렌딩한다.

한손 무기는 왼손 램프를 허리에 건 뒤 오른손 무기를 수납한다. 활은 왼손으로 넘기며, 망치·창은 보조 손을 먼저 뗀다. 긴 지팡이와 창은 자루를 따라 파지 위치를 각각 0.34m·0.58m 옮겨 끝까지 손이 닿도록 했다. 창은 손을 놓고 내려올 때 가슴을 가로지르지 않도록 기존보다 위쪽을 잡는다. 도끼와 망치는 큰 머리가 후드를 피하도록 옆으로 들어 올리고, 뒤로 넘어간 뒤 등에 눕힌다. 망치는 기존 Ready의 손목 보정도 유지한다.

## 전달 파일

| 파일 | 용도 |
|---|---|
| `hero_stow_to_run_v1.blend` | 기존 33본·무기 8종·전환 Action 8개·공통 Run Action 1개 |
| `hero_stow_to_run_animation_library.glb` | 메시 없는 전환 8개와 기존 Run 1개 |
| `equipped/hero_<kind>_stow_to_run.glb` | 무기별 완성형. 해당 전환과 공통 Run 두 클립 |
| `animation_catalog.json` | 무기 키 대응·시작 자세·길이·다음 클립·이벤트·장비 보정 |
| `validation.json` | 바인드·원본 보존·메시 동일성·시작 파지·종료 포즈 검사 |
| `playback_validation.json` | GLB 재수입 후 파지·관절·접지·관통·Run 연결 검사 |
| `arm_quality_validation.json`, `arm_audit_before.json`, `arm_audit_after.json` | 개정 전후 팔 회전 급변과 손목 각도 검사 |
| `delivery_files.json` | 최종 전달 파일 SHA-256 |

메시와 33본 바인드는 [HeroBackCarryRun_v1](../HeroBackCarryRun_v1/README.md)과 같다. 전환용으로 몸이나 무기 형상을 추가 생성하지 않았다. GLB의 본·메시 이름도 유지한다. 모든 완성형에 있는 `HERO_RunBackCarry`의 시간·값·보간 채널은 기존 파일과 동일하다.

## 적용 순서

1. `weapon_key`로 전환 클립과 장착 모델을 고른다. 기존 무기를 손에 든 상태와 같은 위치에서 시작하도록, 등 장착용 메시 보정을 전환 첫 프레임의 무기 본 키로 상쇄했다. 전환 시작부터 이 팩 또는 BackCarryRun 팩의 **같은 보정 메시**를 사용한다.
2. 지정된 `start_pose`에서 전환을 한 번 재생한다. 무기·램프 본의 translation과 rotation을 포함해 전체 몸 애니메이션을 재생한다. 본을 손 위치로 덮어쓰거나 수납 도중 메시 보정을 다시 적용하지 않는다.
3. 후반 디딤에 맞춰 이동 속도를 올린다. 클립은 원점을 이동하지 않으므로 Actor의 이동·방향 회전은 다른 적용 작업에서 처리한다.
4. 끝에서 `HERO_RunBackCarry` **0초**로 바로 이어 재생한다. 끝 포즈와 마지막 진입 프레임은 해당 Run의 0초 및 루프 직전 프레임과 맞춰져 있다. 중간에 Idle을 넣거나 Run의 임의 위상으로 바꾸지 않는다.

카탈로그의 `weapon_back_attach`는 등 고정부에 놓이는 시점, `hands_release`는 손을 떼는 구간, `run_enter`는 공통 달리기 자세에 완전히 들어간 시점이다. 한손 무기에는 `lamp_belt_attach`도 있다. 실제 손 떼기 구간은 `primary_release_start_seconds`~`primary_release_end_seconds`로 기록했다. 이미 키프레임에 부착 이동이 있으므로 이 이벤트만 보고 무기를 재부모화하거나 다른 위치로 순간 이동시킬 필요가 없다.

양손 무기의 램프는 시작부터 허리에 있다. 활은 Draw=0이며 화살은 포함하지 않는다. 이 팩은 일반 주인공용이다. 무기와 팔이 융합된 오염 외형은 별도 팩이다. 게임 상태 선택·입력·빌드 작업은 포함하지 않는다.

## 검수와 재생성

8개 완성형을 재수입해 각각 241개 포즈에서 손을 놓기 전의 파지, 팔·다리 이음새와 지면을 검사했다. 61개 구간 포즈에서 무기와 머리·후드·몸통·망토의 표면 교차를 검사하고, 수납과 팔 회수 중 전완·손 메시가 머리·후드·몸통을 뚫는지도 확인한다. 전환 끝과 마지막 진입 프레임이 다음 Run과 맞는지도 확인했다. 지정 클립에 대한 검사이며, 게임의 임의 시작 상태·블렌딩·지형 접촉은 적용 후 확인한다.

팔 개정 검수는 120fps 키프레임의 로컬·월드 회전을 모두 비교한다. 주 파지 쪽 전완의 최대 회전 속도는 개정 전보다 약 75~94% 감소했고, 수납 구간(정규화 시간 .22~.77)의 리그 축 기준 손목 꺾임은 최대 약 48~54도다. 기존 시작 Ready/Idle와 끝의 Run을 유지하므로 이 각도 비교 범위에서 초기 준비 자세는 제외한다. `scripts/audit_arms.py`, `scripts/validate_arm_quality.py`로 같은 검사와 전후 비교를 재생성한다. 이전 파일은 `revisions/20261127_before_arms`에 보관했다.

Blender 5.2에서 `scripts/build_stow.py`를 실행하고, Python/numpy의 `scripts/validate_stow.py`와 Blender의 `scripts/review_stow.py`로 검사한다. 후자에 `-- render frames`를 붙이면 전체 주요 포즈와 장검·망치·활·창의 연속 프레임을 렌더한다. 이전 파일에 `scripts/audit_arms.py -- assets=이전폴더 label=before`, 현재 파일에 `-- label=after`로 팔 회전을 측정하고 `scripts/validate_arm_quality.py`로 비교한다. Pillow가 있는 Python으로 `scripts/compose_previews.py`, 마지막으로 `scripts/finalize_delivery.py`를 실행한다. 원본 BackCarryRun 및 기존 전투 에셋은 읽기만 한다.
