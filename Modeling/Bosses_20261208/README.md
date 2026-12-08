# 신규 전초기지 보스 4종 — 2026-12-08

현재 `SimpleGame/MonsterDefinitions.cpp`와 `Outposts.h`에서 추가된 보스 4종을 확인하고 제작한 **모델링 전달 팩**이다. 기존 주인공·NPC·몬스터의 로우폴리 스타일과 인간형 약 5등신 비율을 따른다. 게임 코드, 모델 선택 로직, 빌드에는 손대지 않았다.

![보스 4종](previews/boss_lineup.jpg)

## 설정과 외형

| 보스 / 전초기지 | 설정에서 확인한 종·능력 | 전용 모델의 특징 |
| --- | --- | --- |
| 잿더미의 철갑대장 / 잿더미 야영지 | 타락한 성기사 기반, Ward 방어 | 폐쇄형 볏 투구, 넓은 중첩 견갑, 그을린 장교 천, 대형 철갑 방패·처형검 |
| 핏가시 왕관의 사슴 / 가시숲 둥지 | 사슴 기반, Charge 돌진 | 일반 사슴보다 넓고 높게 갈라진 핏가시 뿔, 뼈 이마 장식, 수피·뿌리 견갑, 다리 가시 |
| 채석장의 균열거수 / 오염된 채석장 | 곰 기반, Slam 강타 | 비대칭의 깨진 채석 암반 등판, 드러난 균열, 바위 전완, 부서진 바위 이마 |
| 붉은 이빨 무리왕 / 붉은 이빨 군락 | 늑대 기반, Pounce 도약 | 앞쪽에 몰린 검붉은 갈기, 붉은 상·하악 송곳니, 끊어진 목걸이·전리품, 흉터 |

이름·기반 종·전초기지·능력은 현재 게임 정의를 근거로 했다. 갑주의 문양, 암석 형상, 전리품 등 세부 외형은 이번 아트 해석이며 새로운 스토리 설정을 확정하는 내용은 아니다. 기존 경작지 수문장과 아자르는 이번 신규 4종의 대상에 포함하지 않았다.

## 전달 파일

- [Blender 원본](bosses_20261208.blend): 보스별 컬렉션 4개. 기본으로 철갑대장이 보이며 다른 보스는 컬렉션 안의 오브젝트 숨김을 해제해 확인한다. 모델들은 내보내기 원점을 맞추기 위해 모두 같은 원점에 있다.
- [AshCaptain.glb](AshCaptain.glb), [ThornCrown.glb](ThornCrown.glb), [QuarryBehemoth.glb](QuarryBehemoth.glb), [FangAlpha.glb](FangAlpha.glb): 각각 조립된 모델·스킨·리그·키프레임 포함.
- [boss_catalog.json](boss_catalog.json): `monster_kind`, `speciesId`, `modelKey`, 메시 목록, 본 계층·바인드 위치, 파트 인덱스, 동작·이벤트·타이밍·상태 연결 정보.
- [integration_manifest.json](integration_manifest.json): 다른 채팅에서 적용할 기존/신규 모델 키 대응표.
- [validation.json](validation.json), [pose_validation.json](pose_validation.json): GLB 구조와 변형 검사 결과.

| modelKey | 파트 메시 | 본 | 키프레임 클립 | 삼각형 | 바인드 외곽 높이 |
| --- | ---: | ---: | ---: | ---: | ---: |
| AshCaptain | 6 | 31 | 14 | 10,769 | 2.679m, 투구 볏 포함 |
| ThornCrown | 5 | 26 | 13 | 8,878 | 3.429m, 큰 뿔 포함 |
| QuarryBehemoth | 5 | 26 | 13 | 10,764 | 2.627m, 암석 포함 |
| FangAlpha | 5 | 25 | 14 | 12,737 | 1.816m, 갈기 포함 |

총 **21개 메시, 54개 클립**이다. 추가 세부 형상은 역할별로 합쳐 메시 증가를 제한했다. `BOSS_<modelKey>_<역할>` 이름과 보스 내 `part_index` 0부터의 연속 인덱스를 사용하며 GLB 노드 extras에도 기록했다. 본 이름은 기존 원형을 유지하고, 장식은 머리·목·몸통·전완 등 실제 움직임을 따라가도록 스키닝했다. 상악 송곳니는 `head`, 하악 송곳니는 `jaw`를 따른다.

## 리깅·동작

기존 `Monsters_v1` 최신 원본에서 체형과 동작을 가져와 보스 전용 형상·크기에 맞게 파생했다. 새 동작 세트를 별도로 창작한 것이 아니라, 검증된 원형 동작을 재사용·조정한 54개 클립이다. 이동은 방향별 복제 없이 **Walk 1개·Run 1개**이며 제자리 동작이다. 방향 회전·이동 거리·판정·오라 VFX는 게임 측에서 적용한다.

사족 3종은 수정된 `대퇴 → 무릎 → 비절 → 중족 → 발/발굽` 뒷다리 계층을 유지한다. 머리·사지 비율을 임의로 늘이지 않고 바인드·메시·위치 키를 같은 비율로 확대했다. 사슴은 큰 뿔이 사망·사망 유지 자세에서 지면을 뚫지 않도록 머리 기울기를 추가 조정했다. 몸통 전체를 띄우지 않아 기존 몸통 접지는 유지한다.

| 보스 | 일반 공격 준비 / 회복 | 특수 행동 준비 | 연결 |
| --- | --- | --- | --- |
| AshCaptain | 0.80 / 1.10초 | 0.75초 | Slash, WardPrepare → WardHold → WardEnd |
| ThornCrown | 0.65 / 1.00초 | 1.05초 | Gore, ChargePrepare → ChargeTravel → ChargeStop |
| QuarryBehemoth | 0.90 / 1.40초 | 1.15초 | Swipe, 연속 Slam 및 Prepare / Impact / Recover |
| FangAlpha | 0.55 / 0.85초 | 0.75초 | Bite, PouncePrepare → PounceTravel → PounceLand |

현재 보스 정의의 준비·회복 시간에 맞춰 키프레임을 구간별로 리타이밍했고, 접촉 이벤트도 함께 이동했다. 클립 이름은 신규 `modelKey` 접두사를 사용한다. 원형 클립은 각 메타데이터의 `source_clip`에 남겼다. 좌표는 m 단위, Blender Z-up / -Y 전방, GLTF Y-up / +Z 전방이며 오브젝트 변환은 항등이다.

## 다른 채팅에서 게임에 적용할 때

현재 게임은 새 보스도 기존 일반 종의 `modelKey`를 재사용한다. **이번 팩은 아직 게임 화면에 연결하지 않았다.** 아래 키 교체 및 런타임 카탈로그 병합은 적용 작업에서 진행한다.

| MonsterKind / 인덱스 | speciesId | 현재 키 → 새 키 |
| --- | --- | --- |
| AshCaptain / 9 | ash_captain | FallenPaladin → AshCaptain |
| ThornCrown / 10 | thorn_crown | ThornStag → ThornCrown |
| QuarryBehemoth / 11 | quarry_behemoth | BlightBear → QuarryBehemoth |
| FangAlpha / 12 | fang_alpha | AshWolf → FangAlpha |

이 팩은 신규 보스 4종만 포함한다. 기존 6종 `monster_catalog.json`을 이 4종 파일로 통째로 교체하면 안 된다. 적용 시 기존 항목을 보존한 채 새 4개 GLB와 카탈로그 항목을 같은 로딩 경로에 병합하거나 별도 팩 로딩을 추가한다. `MonsterKind` 숫자와 기존 일반 종·레거시 인덱스는 바꾸지 않는다. 이후 게임 정의의 타이밍이 변경되면 이 팩의 클립·이벤트도 함께 갱신해야 한다.

## 재생성·검수

Blender 5.2에서 `scripts/build_bosses.py`를 실행하면 현재 원형 파일로부터 새 팩만 재생성한다. `scripts/preview_bosses.py`는 전달 GLB를 다시 불러와 전면·측면·후면·특수 행동 준비 포즈를 렌더한다. `scripts/validate_glbs.py`는 Python+NumPy로 GLB 구조·정규화 웨이트·바인드 행렬·면적 없는 삼각형·모든 동작 채널·루프 연결·이벤트와 공격 시간을 검사한다. `scripts/validate_poses.py`는 원본과 GLB의 변형 결과를 비교하고 애니메이션의 매 3프레임을 검사한다. 원형 Blender/카탈로그 SHA-256도 대조했다. 게임을 빌드하거나 실행한 검사는 아니다.
