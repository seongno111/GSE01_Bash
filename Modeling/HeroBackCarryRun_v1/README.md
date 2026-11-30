# 무기를 등 뒤에 멘 달리기

같은 날 추가한 [HeroBackCarryStow_v1](../HeroBackCarryStow_v1/README.md)에 손의 무기를 등에 고정한 뒤 이 루프로 이어지는 전환 8종이 있다. 전환 끝에서 `HERO_RunBackCarry` 0초로 이어 재생한다.

2026-11-26. 일반 주인공이 무기를 등에 고정하고 양팔을 흔들며 달리는 키프레임 루프 **`HERO_RunBackCarry` 1개**를 제작했다. 기존 5등신 주인공의 33본과 바인드를 사용한다. 장검·지팡이·활·철퇴·도끼·망치·창·단검 8종이 같은 본 애니메이션을 공유한다.

무기는 등판의 가죽 고정부에 대각선으로 장착하고, 램프는 왼쪽 허리에 걸었다. 손에는 장비가 남지 않는다. 하체·몸통·망토는 기존 `HERO_Run`의 움직임을 유지하고 양팔의 스윙과 손목 자세를 새로 만들었다. 원점은 고정되어 있으며 이동 방향은 게임의 Actor 회전으로 정한다.

![등 뒤 장검과 달리기](previews/longsword_back_run.gif)

[무기 8종 비교](previews/back_carry_overview.jpg) · [망치 달리기](previews/warhammer_back_run.gif) · [활 달리기](previews/bow_back_run.gif)

## 전달 파일

| 파일 | 내용 |
|---|---|
| `hero_back_carry_run_v1.blend` | 무기 8종과 공용 모델, 리그, 단일 Action 원본. 기본 표시는 장검 |
| `hero_back_carry_run_animation.glb` | 메시 없는 33본·단일 클립 파일 |
| `equipped/hero_<kind>_back_run.glb` | 등에 맞춰 장비를 배치한 완성형 모델 8개. 각각 동일 클립 1개 |
| `animation_catalog.json` | 무기 키·메시 이름·등 장착 보정·클립 길이·루프 정보 |
| `validation.json` | 9개 GLB의 본·바인드·웨이트·동일 클립·루프·원본 보존 검사 |
| `playback_validation.json` | 8종 재수입 후 장착 고정·관절·지면·무기 관통 검사 |
| `delivery_files.json` | 전달 파일 SHA-256 |

클립은 **2/3초**, 120fps의 81개 샘플이다. 처음과 마지막 포즈가 같으며 반복 재생한다. 8개 완성형의 애니메이션 시간·값·보간 채널은 동일하다. 무기 종류나 화면 방향별 달리기 클립을 추가하지 않았다. 기존 공통 `HERO_Run`과 공격·스킬 파일은 유지했다.

## 다른 작업에서 적용할 때

1. `weapon_key`로 카탈로그의 `variants[]`를 조회한다. 확인용 완성형을 쓰면 해당 장비와 고정부가 이미 배치되어 있다.
2. `HERO_RunBackCarry`를 전체 몸 루프로 재생한다. 본은 이름으로 대응하고 이동과 방향 회전은 게임에서 처리한다.
3. `weapon_r`·`weapon_l`은 기존 손 아래의 본 구조를 유지하면서 **위치와 회전 키로 등판을 따라가도록** 구웠다. 무기 본의 translation 채널을 생략하거나 손 위치로 다시 덮어쓰지 않는다. 램프의 `lamp_pivot`·`lamp_body`도 전체 채널을 재생한다.
4. 기존 모델에 클립만 이식한다면, 현재 사용 중인 무기 메시의 바인드 좌표에도 이 팩의 보정을 적용해야 한다. 카탈로그의 `mesh_bind_adjustment_blender`와 `mesh_bind_adjustment_gltf`는 기존 장착 모델의 메시 좌표에 적용하는 **행 우선 4×4 행렬**이다. 열벡터 기준 `p_back = A × p_source`이며 스키닝 전에 적용한다. 완성형에는 이미 적용되어 있으므로 두 번 적용하지 않는다.
5. 램프 메시와 무기 외형을 중복으로 붙이지 않는다. 등에 있는 무기는 원래 `weapon_r` 또는 활의 `weapon_l`에 강체 웨이트를 사용한다. 가죽 고정부 `HERO_BACKCARRY_00_LeatherHarness`는 `chest` 웨이트다.
6. 일반 전투 상태로 돌아갈 때 기존 무기 바인드 배치와 손 장착을 복원한다. 이 팩에는 달리기 루프만 있으며, 게임 상태 선택과 상태 간 블렌딩은 후속 적용 작업에서 처리한다.

활은 중립 `Draw=0`이며 화살 모델은 포함하지 않는다. 활 본을 새로 손 위치로 고정하지 않는다. 장검은 손잡이가 어깨 위, 검끝이 아래로 향하도록 배치했고 긴 창과 지팡이는 길이를 유지했다. 좌우는 캐릭터 기준, 단위는 미터다. Blender는 Z 위·정면 -Y, GLB는 Y 위·정면 +Z다.

대상은 일반 주인공이다. 팔과 무기가 융합된 오염 모델은 별도 팩 `HeroCorruption_v1`의 외형을 사용한다. 게임 코드·빌드는 이 전달본에 포함하지 않는다.

## 검증과 재생성

완성형 8개를 GLB에서 다시 불러와 각각 161개 포즈를 확인했다. 등 장착의 몸통 대비 위치 오차는 최대 약 0.72mm, 관절 이음새 오차는 약 0.005mm였다. 17개 구간 포즈에서 무기와 후드·머리·몸통·망토의 표면 교차가 없었다. 부츠 최저점은 약 -0.06mm 이내이며 무기는 지면 위에 있다. 시작/끝 포즈, 8종의 애니메이션 동일성, 기존 리그 바인드와 원본 파일 해시를 검사했다. 임의의 게임 블렌딩과 지형 접촉은 적용 후 확인한다.

Blender 5.2에서 `scripts/build_back_carry_run.py`로 제작·내보내기한다. 일반 Python/numpy로 `scripts/validate_back_carry_run.py`, Blender로 `scripts/review_back_carry_run.py`를 실행한다. 렌더는 `-- render`, 대표 무기 3종의 프레임은 `-- render frames kind=longsword,warhammer,bow` 인수를 사용한다. Pillow가 있는 Python으로 `scripts/compose_previews.py`, 마지막으로 `scripts/finalize_delivery.py`를 실행한다.
