# 모델링 에셋

2026-12-08. 신규 전초기지 보스 4종의 전용 외형·리그·파트 메시 21개와 기존 동작을 조정한 54개 클립을 제작했다. 철갑대장·핏가시 왕관 사슴·채석장 균열거수·붉은 이빨 무리왕이며 게임 연결은 별도 작업이다. [신규 보스 원본·GLB·적용 대응표](Bosses_20261208/README.md).

2026-11-30. 수납 시작부터 첫발과 가속을 진행하고 달리면서 머리 위로 무기를 들어 넣도록 개정했다. [원본·GLB·미리보기](HeroBackCarryStow_v1/README.md), [게임 이동 마커 적용 명세](../doc/달리면서_무기수납_적용명세_2026-11-30.md).

2026-11-27. 무기 수납을 머리 위로 들어 어깨 너머에서 아래로 꽂는 방식으로 바꿨다. 전환 8종의 길이는 1.3~1.6초이며 기존 공통 Run으로 연결한다. [새 수납 원본·GLB·이벤트](HeroBackCarryStow_v1/README.md).

2026-11-27. 무기 수납 전환 8종의 팔을 개정했다. 전완 회전 뒤집힘과 과도한 손목 꺾임을 줄이고, 손을 놓은 후 몸 바깥을 돌아 달리기로 복귀하도록 수정했다. [개정 원본·GLB·검수](HeroBackCarryStow_v1/README.md).

2026-11-26. 손에 든 무기를 등 뒤에 고정한 뒤 `HERO_RunBackCarry`로 이어지는 전환을 추가했다. 무기 8종의 파지와 길이에 맞춘 수납 클립이며 달리기 루프는 공통 1개다. [수납 전환 원본·GLB·연결 규격](HeroBackCarryStow_v1/README.md).

2026-11-26. 무기를 등 뒤에 메고 양팔을 흔들며 달리는 `HERO_RunBackCarry` 루프 1개를 추가했다. 무기 8종이 같은 클립을 사용하며 램프는 허리에 고정한다. [원본·GLB·적용 규격과 미리보기](HeroBackCarryRun_v1/README.md).

2026-11-24. 오염된 주인공의 무기 융합 외형 8종을 추가했다. 무기가 연결된 팔을 비대하게 만들고 40개 공용 메시와 무기 키별 조립 인덱스로 구성했다. 기존 33본·49개 동작과 호환된다. [모델·모듈 조립·미리보기](HeroCorruption_v1/README.md).

2026-11-23. NPC 공용 파트 51개·직군 5종과 몬스터 11종을 주인공의 5등신 체형과 디테일에 맞춰 개정했다. 인간형 리깅·135개 동작을 조정하고 사족의 40개 동작과 관절을 유지했다. [개정 파일과 미리보기](CharacterQuality_20261123/README.md).

2026-11-10. 주인공을 약 5등신으로 개정하고 옷과 장비에 형상을 보강했다. 새 체형에 맞춰 기존 49개 동작의 파지와 가감속을 다시 구웠다. [체형 및 애니메이션 개정](HeroWeaponAnimations_v1/README.md).

2026-11-10. 주인공 동작 41개를 개정하고 무기 전용 스킬 8개를 추가했다. 공통 이동, 검술, 피격과 일어나기, 무기별 기술이 포함된다. [주인공 애니메이션 49개](HeroWeaponAnimations_v1/README.md).

2026-11-05 전달: [새 무기용 주인공 애니메이션 30개](HeroWeaponAnimations_v1/README.md). 지팡이·활·철퇴·도끼·망치·창·단검의 준비·공격·방어/집중/조준을 제작했다. 활 시위·활대 변형과 장전·발사 동작을 포함한다. 기존 Walk/Run 각 1개와 원래 주인공 리그는 유지하며 게임 적용은 별도 작업이다.

2026-11-02 전달: [사족 동물 관절·40개 동작 개정](AnatomyRevision_20261102/README.md), [주인공 교체 무기 7종과 화살](HeroWeapons_v1/README.md), [외부 지형 설정에 맞춘 청크 지형](WorldChunks_v1/README.md). 지형은 기본 24변형·장소 12변형과 전이 8조합이며, 지면은 8×8 청크당 하나의 메시다. 게임 코드·빌드는 별도 적용 작업이다.

2026-10-29 최종 정리: [걷기·달리기 공통 클립](LocomotionShared_20261029/README.md). 각 캐릭터는 Walk 1개·Run 1개를 사용하고 방향은 게임 로직에서 회전시킨다. 화면별 이동·대기 및 본에 구운 회전 클립을 현재 원본·GLB·카탈로그에서 제거했다. 이전 DirectionalMotion 패키지는 이력용이다.

2026-10-27 수정: [마을별 메인 건물 6종 랜드마크](Villages_v1/LANDMARKS_20261027.md). 기존 6개 CHAPEL 키를 유지하면서 쌍탑 대성당·태양 첨탑 수도원·지휘 요새·시계탑 상인회관·천구 관측소·송곳니 두목 전당으로 형상을 교체했다. [랜드마크 비교](Villages_v1/previews/landmarks_overview.jpg).

2026-10-26 추가 전달본:

- [마을 성향별 6세트·36개 건물](Villages_v1/README.md): 문화별 주택·성당·작업장·성문·담장과 배치 예시
- [신규 몬스터 6종·리깅·123개 클립](Monsters_v1/README.md): `modelKey` 기반 별도 팩
- [망토·성당 지붕 수정 및 적용 인계](Repairs_20261026/README.md): 기존 Hero_v1과 LowPolyKit_v3의 이름·인덱스를 유지한 수정

현재 권장본은 **LowPolyKit_v3**다. NPC·몬스터 리깅과 키프레임 애니메이션, 확장한 환경 모델이 포함되어 있다. 게임 적용과 빌드는 별도 작업에서 진행한다.

주인공은 별도의 **Hero_v1** 에셋이다. 후드·견갑·가죽 바지에 왼손 램프와 오른손 롱소드를 갖추고, v3와 호환되는 기본 본 이름을 사용한다.

- [주인공 원본](Hero_v1/hero_v1.blend)
- [주인공 GLB](Hero_v1/hero_rigged.glb)
- [주인공 파트·리깅 규격](Hero_v1/README.md)

- [v3 조립·리깅·애니메이션 규격](LowPolyKit_v3/README.md)
- [v3 Blender 원본](LowPolyKit_v3/lowpoly_kit_v3.blend)
- [v3 모델 카탈로그](LowPolyKit_v3/asset_catalog.json)
- [v3 애니메이션과 게임 행동 대응](LowPolyKit_v3/animation_catalog.json)
- [v3 주민별 외형 정보](LowPolyKit_v3/npc_appearance_assignments.json)

v3에서는 폐쇄형 기사 투구에 옆·뒤 보호판을 추가하고 내부의 실제 머리를 유지했다. v2에서 사용했던 폐쇄형 투구의 head=-1 규칙은 v3에 적용하지 않는다. 모든 머리 장비는 헤어만 숨긴다.

이전 정적 모델링 버전:

- [v2 조립 규격과 전달 파일](LowPolyKit_v2/README.md)
- [v2 Blender 원본](LowPolyKit_v2/lowpoly_kit_v2.blend)
- [v2 NPC 카탈로그](LowPolyKit_v2/asset_catalog.json)
- [v2 주민별 외형 정보](LowPolyKit_v2/npc_appearance_assignments.json)
- [이전 v1 규격](LowPolyKit_v1/README.md)

v2부터 headgear 슬롯 20을 추가했으며 v3도 21슬롯 순서를 유지한다. 적용 시 선택한 버전의 규격과 카탈로그를 함께 사용한다.
