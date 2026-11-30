# 달리면서 무기를 등 뒤에 메는 전환

2026-11-30. **달리기 시작과 수납을 동시에** 하도록 개정했다. 첫 프레임의 준비 자세에서 바로 첫발을 내딛고 0.30초에 달리기 속도, 0.32초에 공통 달리기 하체로 연결한다. 상체는 달리는 동안 머리 위로 무기를 들어 등에 꽂는다. 이동 시작은 수납 완료를 기다리지 않는다.

게임 적용에는 새 이동 마커 연결이 필요하다. 현재 로더는 `hands_release` 이후에 가속하므로, [달리면서 수납 적용 명세](../../doc/달리면서_무기수납_적용명세_2026-11-30.md)의 `movement_start`·`movement_full_speed` 대응을 사용한다. 이 전달본은 모델·애니메이션·메타데이터와 적용 명세다.

상체는 **머리 위로 들어 올리기 → 어깨 너머로 넘기기 → 고정부 위에 정렬하기 → 아래로 꽂기 → 손 놓기** 순서다. 팔을 높이 들 때 쇄골·어깨도 함께 올라간다. 달리는 몸통과 후드를 피하도록 뒤쪽 경로에 여유를 주고 철퇴·망치의 마지막 기울기를 조정했다. 손을 놓은 후에는 팔을 몸 바깥으로 빼며 달리기의 팔 스윙으로 돌아온다.

장검·지팡이·활·철퇴·도끼·망치·창·단검의 전환 8개다. 클립 이름과 다음 동작인 **`HERO_RunBackCarry` 1개**를 유지한다. 수납 길이는 **1.3~1.6초**이며 그동안 달리기를 계속한다. 적용 시 길이와 이벤트는 갱신된 카탈로그를 사용한다.

![장검 수납과 달리기](previews/longsword_stow_to_run.gif)

[8종 전환 비교](previews/stow_overview.jpg) · [망치 전환](previews/warhammer_stow_to_run.gif) · [활 전환](previews/bow_stow_to_run.gif) · [창 전환](previews/spear_stow_to_run.gif)

## 클립

| 무기 | 전환 클립 | 길이 | 시작 자세 |
|---|---|---:|---|
| 장검 | `HERO_StowToRun_Sword` | 1.40초 | `HERO_Idle` |
| 지팡이 | `HERO_StowToRun_Staff` | 1.50초 | `HERO_Staff_Ready` |
| 활 | `HERO_StowToRun_Bow` | 1.40초 | `HERO_Bow_Ready` |
| 철퇴 | `HERO_StowToRun_Mace` | 1.50초 | `HERO_Mace_Ready` |
| 도끼 | `HERO_StowToRun_Axe` | 1.50초 | `HERO_Axe_Ready` |
| 전투 망치 | `HERO_StowToRun_Hammer` | 1.60초 | `HERO_Hammer_Ready` |
| 창 | `HERO_StowToRun_Spear` | 1.60초 | `HERO_Spear_Guard` |
| 단검 | `HERO_StowToRun_Dagger` | 1.30초 | `HERO_Dagger_Ready` |

모두 120fps·한 번 재생·원점 고정이다. 창은 뒤쪽 자루가 몸통을 지나가지 않는 기존 Guard 자세를 시작점으로 사용한다. 다른 상태에서 시작할 때는 해당 시작 자세로 블렌딩한다.

한손 무기는 왼손 램프를 허리에 걸면서 오른손 무기를 수납한다. 활은 왼손으로 넘기며, 망치·창은 보조 손을 먼저 뗀다. 긴 지팡이와 창은 자루를 따라 파지 위치를 각각 0.34m·0.58m 옮긴다. 무기를 옆에서 올려 손이 머리 위를 지나게 한 다음 뒤로 넘긴다. 활의 아래쪽 끝, 도끼·망치의 머리는 후드를 피하도록 방향을 조정했다. 장검 8cm·창 18cm·나머지 24cm를 고정부 축을 따라 아래로 밀어 넣으며 마지막 각도를 맞춘다. 망치는 기존 Ready의 손목 보정도 유지한다.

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
| `native_validation.json` | Blender 원본과 전달 GLB의 스킨 변환 비교 |
| `delivery_files.json` | 최종 전달 파일 SHA-256 |

메시와 33본 바인드는 [HeroBackCarryRun_v1](../HeroBackCarryRun_v1/README.md)과 같다. 전환용으로 몸이나 무기 형상을 추가 생성하지 않았다. GLB의 본·메시 이름도 유지한다. 모든 완성형에 있는 `HERO_RunBackCarry`의 시간·값·보간 채널은 기존 파일과 동일하다.

## 적용 순서

1. `weapon_key`로 전환 클립과 장착 모델을 고른다. 기존 무기를 손에 든 상태와 같은 위치에서 시작하도록, 등 장착용 메시 보정을 전환 첫 프레임의 무기 본 키로 상쇄했다. 전환 시작부터 이 팩 또는 BackCarryRun 팩의 **같은 보정 메시**를 사용한다.
2. 지정된 `start_pose`에서 전환을 한 번 재생한다. 무기·램프 본의 translation과 rotation을 포함해 전체 몸 애니메이션을 재생한다. 본을 손 위치로 덮어쓰거나 수납 도중 메시 보정을 다시 적용하지 않는다.
3. 0초의 `movement_start`부터 Actor 이동을 허용하고, 0.30초의 `movement_full_speed`까지 가속한다. 이미 걷고 있다면 현재 속도를 초기값으로 사용한다. 클립은 원점 고정이므로 실제 이동·방향 회전은 적용 작업에서 연결한다.
4. 끝에서 `HERO_RunBackCarry` **0초**로 바로 이어 재생한다. 끝 포즈와 마지막 진입 프레임은 해당 Run의 0초 및 루프 직전 프레임과 맞춰져 있다. 중간에 Idle을 넣거나 Run의 임의 위상으로 바꾸지 않는다.

이동 마커 `movement_start`는 0초, `movement_full_speed`는 0.30초다. 상체 이벤트는 `weapon_overhead`(44%), `back_insertion_start`(64%), `weapon_back_attach`(78%), `hands_release`(81%), `run_enter`(98%) 순서다. `run_enter`는 상체 복귀 시각이며 이동 가속 완료 시각으로 사용하지 않는다. 한손 무기에는 `lamp_belt_attach`도 있다. 실제 손 떼기 구간은 79~98%다. `insertion_stroke_m`·`insertion_axis_blender_rest`는 꽂는 거리와 방향이다. 이미 키프레임에 부착 이동이 있으므로 무기를 다시 부모화하거나 순간 이동시키지 않는다.

양손 무기의 램프는 시작부터 허리에 있다. 활은 Draw=0이며 화살은 포함하지 않는다. 이 팩은 일반 주인공용이다. 무기와 팔이 융합된 오염 외형은 별도 팩이다. 게임 상태 선택·입력·빌드 작업은 포함하지 않는다.

## 검수와 재생성

8개 완성형을 재수입해 각각 241개 포즈에서 손을 놓기 전의 파지, 팔·다리 이음새와 지면을 검사했다. 61개 구간 포즈에서 무기와 머리·후드·몸통·망토의 표면 교차를 검사하고, 수납과 팔 회수 중 전완·손 메시가 머리·후드·몸통을 뚫는지도 확인한다. 전환 끝과 마지막 진입 프레임이 다음 Run과 맞는지도 확인했다. 지정 클립에 대한 검사이며, 게임의 임의 시작 상태·블렌딩·지형 접촉은 적용 후 확인한다.

시작 0.05/0.10/0.20초의 발 이동과 0.35/0.55초의 하체가 공통 Run과 일치하는지 검사한다. 팔은 120fps 키프레임의 로컬·월드 회전을 비교하며, 수납 구간(.22~.77)의 리그 축 기준 손목 꺾임은 최대 약 48~49도다. 시작 Ready/Idle/Guard는 유지한다. 장갑이 후드보다 올라가는지와 지정 축으로 내려 꽂히는지도 측정한다. 이전 파일은 `revisions/20261127_before_arms`, `revisions/20261127_before_overhead`, `revisions/20261130_before_running_stow`에 보관했다.

Blender 5.2에서 `scripts/build_stow.py`를 실행한다. 라이브러리는 `sync_animation_library.py`가 완성형 GLB의 채널을 그대로 복사해 동기화한다. Python/numpy의 `validate_stow.py`, Blender의 `validate_native.py`, `review_stow.py`로 검사한다. 후자에 `-- render frames dual`을 붙이면 주요 포즈와 장검·망치·활·창의 프레임, 장검의 정면·후면을 렌더한다. `audit_arms.py -- label=after`와 `validate_arm_quality.py`로 회전을 검사한다. Pillow가 있는 Python으로 `compose_previews.py`, 마지막으로 `finalize_delivery.py`를 실행한다. 원본 BackCarryRun 및 기존 전투 에셋은 읽기만 한다.
