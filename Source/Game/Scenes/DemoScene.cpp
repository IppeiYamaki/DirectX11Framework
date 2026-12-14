#include "Game/Scenes/DemoScene.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MeshPrimitives.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/Input.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/AudioListener.h"
#include "Engine/Scene/Components/AudioSource.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/ParticleEmitter.h"
#include "Engine/Scene/Components/Rigidbody.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/BoneSwing.h"
#include "Game/Components/HopSequence.h"
#include "Game/Components/MotionSwitcher.h"
#include "Game/Components/MouseRayProbe.h"
#include "Game/Components/Spinner.h"
#include "Game/Components/TriggerIndicator.h"
#include "Game/Components/UiToggleButton.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Render/DebugDraw.h"
#endif

namespace {
    /// @brief 読み込んだときのカメラの位置（原点を見る）。Marker の 1 つ目と人形の前は、この位置へ向ける。
    /// @note  カメラは SceneViewCameraController で動くが、Marker と人形の向きは、読み込んだときに決めたまま変わらない。
    ///        物の置き方の注（画面のどこに見えるか、Debug 構成の窓に隠れないか）も、読み込んだときの視点（この位置から原点を見る）でのもの。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.5f, -5.0f);

    /// @brief カメラの背景の色（明るい青みの灰色。黒に近い輪郭線と暗い色の物が、背景に埋もれないように）。MainCamera には空（SkyComponent）を
    ///        付けるので、背景には見えない（消す色としてだけ使う。空を止めると、この色の背景に戻る）。
    constexpr Engine::Vector4 kClearColor(0.62f, 0.66f, 0.72f, 1.0f);

    /// @brief MainCamera の空の地面の色（地平線より下の色）。読み込んだときの視点では、背景の大半がこの色になるので、背景の色（kClearColor）に近い
    ///        明るい青みの灰色にして、黒に近い輪郭線と暗い色の物が埋もれないようにする（SkyComponent の既定は暗い灰褐色）。
    constexpr Engine::Vector3 kSkyGroundColor(0.55f, 0.58f, 0.63f);

    /// @brief MainCamera のブルームの閾値と強さ（火花と、白より明るい面（Toon の球のハイライトなど）がにじむ。煙は光らない）。
    constexpr float kBloomThreshold = 1.0f;
    constexpr float kBloomIntensity = 0.5f;

    /// @brief 投げる立方体を置き直す位置。
    constexpr Engine::Vector3 kThrowStartPosition(-3.2f, -1.5f, 0.5f);

    /// @brief 投げ上げる速度。
    constexpr Engine::Vector3 kThrowVelocity(0.6f, 6.0f, 0.0f);

    /// @brief 物体がこれより下に落ちたら（画面の下の外に出たら）、元の位置に戻す（投げた立方体と、積み重ねる箱）。
    constexpr float kRespawnHeight = -6.5f;

    /// @brief Trigger の板の位置（投げた立方体が、上がるときと落ちるときの 2 回通る）。
    constexpr Engine::Vector3 kGatePosition(-2.9f, -0.5f, 0.5f);

    /// @brief Trigger の板の大きさ（標準の立方体のメッシュに掛ける）。
    constexpr Engine::Vector3 kGateScale(1.4f, 0.1f, 1.4f);

    /// @brief Trigger の板の、何も重なっていないときの色。
    constexpr Engine::Vector4 kGateIdleColor(0.45f, 0.45f, 0.5f, 1.0f);

    /// @brief Trigger の板の、何かが重なっているときの色。
    constexpr Engine::Vector4 kGateActiveColor(1.0f, 0.85f, 0.2f, 1.0f);

    /// @brief 右の床の位置と大きさ（上の面の高さは -1.5）。
    constexpr Engine::Vector3 kFloorPosition(2.9f, -1.6f, 0.5f);
    constexpr Engine::Vector3 kFloorScale(3.2f, 0.2f, 2.0f);

    /// @brief 積み重ねる箱の大きさ（辺の長さ）と、落とし始める位置（少しずつ横にずらす）。
    constexpr float kStackBoxSize = 0.5f;
    constexpr Engine::Vector3 kStackDropPositions[] = {
        { 3.4f, 0.0f, 0.5f },
        { 3.45f, 0.8f, 0.5f },
        { 3.35f, 1.6f, 0.5f },
    };

    /// @brief 傾けたカプセル（静的な Collider と、同じ半径と高さのカプセルの Mesh）の位置、傾き（Z 軸の周りの角度）、半径、高さ（両端の半球を含む）、色。
    constexpr Engine::Vector3 kCapsulePosition(0.0f, -1.3f, 0.5f);
    constexpr float kCapsuleTiltDegrees = 30.0f;
    constexpr float kCapsuleRadius = 0.3f;
    constexpr float kCapsuleHeight = 1.2f;
    constexpr Engine::Vector4 kCapsuleColor(0.55f, 0.75f, 0.55f, 1.0f);

    /// @brief 止めたまま前を、読み込んだときのカメラの位置へ向ける Marker の位置。
    /// @note  Marker は 2 つとも奥に置き、子の立方体の回る道（半径 1.8、y = 0）、投げる立方体の道、カプセル、右の床から離す。
    ///        モデルの底（y = 0）を、右の床の上の面と同じ高さにする。x は、読み込んだときの視点で、回る親の立方体に正面が隠れない所にする。
    constexpr Engine::Vector3 kMarkerPosition(-1.5f, -1.5f, 2.2f);

    /// @brief 回る Marker の位置。
    constexpr Engine::Vector3 kSpinningMarkerPosition(1.5f, -1.5f, 2.2f);

    /// @brief Marker のモデル（Assets からの相対パス。色とテクスチャは、隣の Marker.mtl から読む）。
    constexpr std::string_view kMarkerModelPath = "Models/Marker/Marker.obj";

    /// @brief 回る Marker の鼻の色（.mtl の橙の代わり）。
    constexpr Engine::Vector4 kSpinningMarkerNoseColor(0.2f, 0.45f, 1.0f, 1.0f);

    /// @brief 回る Marker の鼻の発光の強さ（発光の見本。Lit の物の、1 つの材質だけが光る）。
    /// @note  鼻の色 × 強さ を、光と影の後の色に足す。足した後の青が 1 を超えるので（足す色だけでは青がちょうど 1 で、光の分が乗る）、
    ///        MainCamera のブルーム（閾値 1）で鼻の周りに青い暈が出る。1.0 は、鼻が水色に明るくなっても形が残り、暈は鼻の周りに薄く出るだけで、
    ///        左奥の止まった Marker には届かない値（読み込んだときの視点で、鼻が見える向きに回った絵で決めた）。
    constexpr float kSpinningMarkerNoseEmission = 1.0f;

    /// @brief 格子の箱の位置。
    /// @note  左上の、何も通らない所に置く（子の立方体の回る道、投げる立方体の道、Marker より上）。
    ///        Debug 構成でも、読み込んだときの視点で、左の階層の窓と、上の真ん中のデバッグの窓に隠れない所にする。
    constexpr Engine::Vector3 kLatticeCubePosition(-2.1f, 1.1f, 1.8f);

    /// @brief 格子の箱の色（白の格子の Lattice.png に掛ける）。
    constexpr Engine::Vector4 kLatticeCubeColor(0.3f, 0.85f, 0.75f, 1.0f);

    /// @brief 格子の箱に貼るテクスチャ（Assets からの相対パス。穴はアルファ 0）。
    constexpr std::string_view kLatticeTexturePath = "Textures/Lattice.png";

    /// @brief ガラスの箱の組の位置（空の親。Y 軸の周りに回す）。
    /// @note  右上の、何も通らない所に置く（格子の箱と左右で向かい合う。回る Marker より上で、右の床に落とす箱の道より左）。
    ///        Debug 構成でも、読み込んだときの視点で、上の真ん中のデバッグの窓と、右のインスペクターの窓に隠れない所にする。
    constexpr Engine::Vector3 kGlassPairPosition(2.1f, 1.1f, 1.8f);

    /// @brief ガラスの箱の組を回す速さ（1 秒あたりの度）。
    constexpr float kGlassPairSpinDegrees = 30.0f;

    /// @brief 赤のガラスの箱の、親から見た位置（青の箱は、親を挟んだ逆の位置）。
    /// @note  回ると、カメラから見た 2 つの箱の前後が入れ替わる。斜めに置き、回り始め（時間を止めた画面）でも 2 つが重なって見えるようにする。
    constexpr Engine::Vector3 kGlassBoxOffset(0.25f, 0.0f, 0.35f);

    /// @brief ガラスの箱の大きさ（辺の長さ）。
    constexpr float kGlassBoxSize = 0.5f;

    /// @brief 赤と青のガラスの箱の色（A = 0.4。AlphaMode は Opaque のままで、A が 1 未満なので、透明のパスで後ろの色と混ぜて描く）。
    constexpr Engine::Vector4 kGlassRedColor(1.0f, 0.2f, 0.15f, 0.4f);
    constexpr Engine::Vector4 kGlassBlueColor(0.15f, 0.4f, 1.0f, 0.4f);

    /// @brief 球のモデル（Assets からの相対パス。半径 0.5 の UV 球で、隣の ToonBall.mtl の材質は白の Body が 1 つ）。
    constexpr std::string_view kToonBallModelPath = "Models/ToonBall/ToonBall.obj";

    /// @brief Lit の球、加算のスフィアの Toon の球、乗算のスフィアの Toon の球の位置（左から順に、横に並べる）。
    /// @note  手前の下の、何も通らない所に置く（投げる立方体の道より右、右の床より下で、カプセルと Marker より手前）。
    ///        Debug 構成でも、読み込んだときの視点で、左の階層の窓と、右のインスペクターの窓に隠れない所にする。
    constexpr Engine::Vector3 kLitBallPosition(-0.9f, -2.2f, -1.0f);
    constexpr Engine::Vector3 kToonBallPosition(0.25f, -2.2f, -1.0f);
    constexpr Engine::Vector3 kToonBallSoftPosition(1.4f, -2.2f, -1.0f);

    /// @brief Lit の球と、加算のスフィアの Toon の球の色（同じ色にして、陰の付き方を比べる）。
    constexpr Engine::Vector4 kToonBallColor(1.0f, 0.6f, 0.25f, 1.0f);

    /// @brief 乗算のスフィアの Toon の球の色（水色）。
    constexpr Engine::Vector4 kToonBallSoftColor(0.55f, 0.8f, 1.0f, 1.0f);

    /// @brief 加算のスフィアの Toon の球の輪郭線の色（黒に近い色）と太さ（Material::SetOutlineSize。1 で、近くではワールドで 4.6 mm）。
    constexpr Engine::Vector4 kToonBallOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr float kToonBallOutlineSize = 1.5f;

    /// @brief 乗算のスフィアの Toon の球の輪郭線の色（紺）と太さ（加算の球より太くして、太さの違いを比べる）。
    constexpr Engine::Vector4 kToonBallSoftOutlineColor(0.05f, 0.08f, 0.3f, 1.0f);
    constexpr float kToonBallSoftOutlineSize = 2.5f;

    /// @brief 乗算のスフィアの Toon の球の、段の付いた反射（Material::SetSpecularEnabled。光の側の白い段）の色、強さ（大きいほど光る所が小さい）、
    ///        やわらかさ（0 で硬い段）。加算のスフィアの球には付けない（スフィアの足し算と二重に光るため）。
    constexpr Engine::Vector3 kToonBallSoftSpecularColor(0.5f, 0.5f, 0.5f);
    constexpr float kToonBallSoftSpecularPower = 40.0f;
    constexpr float kToonBallSoftSpecularSoftness = 0.0f;

    /// @brief 同じ球の N·V のリム（Material::SetRimEnabled。視線と平行に近い縁の光）の色、鋭さ（大きいほど縁が細い）、やわらかさ。
    constexpr Engine::Vector3 kToonBallSoftRimColor(0.6f, 0.7f, 0.8f);
    constexpr float kToonBallSoftRimPower = 3.0f;
    constexpr float kToonBallSoftRimSoftness = 0.5f;

    /// @brief Lit の球の、やわらかい反射（Lit でも効く見本）の色、強さ、やわらかさ（1 でなだらか）。
    constexpr Engine::Vector3 kLitBallSpecularColor(0.3f, 0.3f, 0.3f);
    constexpr float kLitBallSpecularPower = 40.0f;
    constexpr float kLitBallSpecularSoftness = 1.0f;

    /// @brief 2 つの Toon の球のトゥーン（縦のランプ。上半分が白、下半分が少し青い灰色）。
    constexpr std::string_view kToonRampTexturePath = "Textures/ToonRamp.png";

    /// @brief 加算のスフィア（真ん中は黒で、縁ほど明るく、左上ほど明るい縁の光）。
    constexpr std::string_view kSphereRimTexturePath = "Textures/SphereRim.png";

    /// @brief 乗算のスフィア（左上が白で、縁に向かって灰色になる、やわらかい陰）。
    constexpr std::string_view kSphereSoftTexturePath = "Textures/SphereSoft.png";

    /// @brief PMX の球のモデル（Assets からの相対パス。半径 0.5 の UV 球で、材質は上の半球の「本体」と下の半球の「下」の 2 つ。
    ///        トゥーンは ToonRamp.png、「本体」のスフィアは SphereRim.png（加算）で、どちらも .pmx のテクスチャの表が指す）。
    constexpr std::string_view kPmxBallModelPath = "Models/PmxBall/PmxBall.pmx";

    /// @brief PMX の球の位置。
    /// @note  3 つの球の並びの左の、何も通らない所に置く（画面で、投げる立方体が落ちる道より左。手前にあるので、近いと落ちる立方体を隠す）。
    ///        Debug 構成でも、読み込んだときの視点で、左の階層の窓に隠れない所にする。
    constexpr Engine::Vector3 kPmxBallPosition(-2.7f, -2.2f, -1.0f);

    /// @brief PMX の人形のモデル（Assets からの相対パス。高さ 1.2 m の箱と円柱の人形で、骨は 70 本（標準の名前の 28 本。脚の頂点は足D、ひざD、足首D に
    ///        だけ重みがあり、D 骨は回転の付与で足、ひざ、足首についてくる。後ろに、頭の左右の髪の房 2 本（3 段）と、ひざ丈のスカート（12 列 × 3 段）の
    ///        揺れものの骨 42 本）。材質は「体」「頭」「髪」「スカート」の 4 つで、値は .pmx から入る。剛体 51（頭、体、足、上腕は骨に付いて動き、房と
    ///        スカートは物理で動く）とジョイント 78 で、Animator に物理の表を渡して揺らす（房は頭の振りで、スカートは左足の振りに押されて揺れる）。
    ///        モーフは 4 つ（まばたき（頂点）、赤面（材質「頭」の加算）、青白い（材質「頭」の乗算）、にっこり（まばたきと赤面のグループ））で、
    ///        Animator にモーフの表を渡すが、コードでは重みを置かない（まばたきと赤面はモーションのキーで動き、ほかは 0。まばたきとにっこりは
    ///        同じ目の頂点を動かし、両方が強く効くと目の箱が裏返る））。
    constexpr std::string_view kPmxDollModelPath = "Models/PmxDoll/PmxDoll.pmx";

    /// @brief PMX の人形のモーション（Assets からの相対パス。自作の VMD で、長さは 120 フレーム（4 秒。ループで再生する）。動かすのはセンター（上下）、上半身（ひねり）、
    ///        首（かしげ）、左ひじ（上げた左腕の先で手を振る）、右ひじ、左ひざだけで、コードのポーズと BoneSwing の骨にはキーが無い。
    ///        どの骨も 0 フレームと最後のフレームは休みの姿勢）。モーフのキーは、まばたき（2 秒ごとに、43 フレームと 103 フレームで閉じる）と
    ///        赤面（0 から 60 フレームの 0.8 まで上がって 0 に戻る）だけで、どちらも 0 フレームと最後のフレームは 0。青白いとにっこりにはキーが無い。
    constexpr std::string_view kPmxDollMotionPath = "Models/PmxDoll/PmxDollWave.vmd";

    /// @brief 人形の MotionSwitcher の、混ぜる秒数（インスペクターの欄で変えられる）。
    constexpr float kPmxDollMotionFadeSeconds = 0.5f;

    /// @brief 音の見本のファイル（Assets からの相対。自作。作り方は Assets/README.md）。
    constexpr std::string_view kDemoBgmPath = "Sounds/DemoBgm.wav";
    constexpr std::string_view kDemoHumPath = "Sounds/DemoHum.wav";
    constexpr std::string_view kDemoBeepPath = "Sounds/DemoBeep.wav";

    /// @brief PMX の人形の足元の位置。
    /// @note  PMX の球と Lit の球の上の空いている所に置く（左腕を上げても、左の床と Marker に届かない）。投げる立方体は人形の後ろを通り、子の立方体は、
    ///        回る道の手前の側で人形の頭と左腕の前を通る（時間を止めた画面では重ならない）。Debug 構成でも、読み込んだときの視点で、左の階層の窓と、上の真ん中の
    ///        デバッグの窓に隠れない所にする。
    constexpr Engine::Vector3 kPmxDollPosition(-1.7f, -2.0f, -0.2f);

    /// @brief 影を受ける地面（描くだけで、Collider は付けない）の中心と大きさと色。1 辺 1 の平面を伸ばす。面は y = -2.75（手前の球の下の端 -2.7 の
    ///        少し下）で、x は -2.0〜4.5、z は -2.0〜3.0（手前の球、人形、Marker、右の床の下）。
    /// @note  投げる立方体は、左（x が -2.4 ほど）で地面の高さを通って下へ落ちる（y = -6.5 で投げ直す）ので、地面の左の端を x = -2.0 にして、
    ///        立方体が地面を抜けて見えないようにする。左の PMX の球（x = -2.7）は、地面の外になる。
    constexpr Engine::Vector3 kShadowGroundPosition(1.25f, -2.75f, 0.5f);
    constexpr Engine::Vector3 kShadowGroundScale(6.5f, 1.0f, 5.0f);
    constexpr Engine::Vector4 kShadowGroundColor(0.45f, 0.47f, 0.5f, 1.0f);

    /// @brief 点光源の見本（橙の松明の光。影は落とさない）の位置、色、強さ、届く範囲（m）。手前の 3 つの球の少し上の前に置く。
    constexpr Engine::Vector3 kPointLightPosition(0.3f, -1.4f, -2.0f);
    constexpr Engine::Vector3 kPointLightColor(1.0f, 0.6f, 0.25f);
    constexpr float kPointLightIntensity = 0.4f;
    constexpr float kPointLightRange = 3.0f;

    /// @brief スポットの見本（青白い光。影は落とさない）の位置、照らす先、色、強さ、届く範囲（m）、外側と内側の全角（度）。
    ///        人形の右の、影の地面（ShadowGround）の上を照らす。
    constexpr Engine::Vector3 kSpotLightPosition(-0.6f, -0.5f, 0.6f);
    constexpr Engine::Vector3 kSpotLightTarget(-0.6f, -2.75f, 0.8f);
    constexpr Engine::Vector3 kSpotLightColor(0.7f, 0.8f, 1.0f);
    constexpr float kSpotLightIntensity = 2.5f;
    constexpr float kSpotLightRange = 8.0f;
    constexpr float kSpotLightAngleDegrees = 40.0f;
    constexpr float kSpotLightInnerAngleDegrees = 25.0f;

    // 画面の 2D の UI の見本（CreateUiDemo）。値は基準の解像度（Scene の UI の設定の既定の 1280 × 720）の画素で、y は上向き
    /// @brief 下の端に横いっぱいに伸びる帯の高さと色（黒の半透明）。
    constexpr float kUiBottomBarHeight = 88.0f;
    constexpr Engine::Vector4 kUiBottomBarColor(0.0f, 0.0f, 0.0f, 0.35f);
    /// @brief 帯の上の真ん中のボタンの、下の端からの位置、大きさ、色と、押している間の明るい色。
    constexpr Engine::Vector2 kUiButtonPosition(0.0f, 16.0f);
    constexpr Engine::Vector2 kUiButtonSize(240.0f, 56.0f);
    constexpr Engine::Vector4 kUiButtonColor(0.2f, 0.45f, 0.85f, 0.9f);
    constexpr Engine::Vector4 kUiButtonPressedColor(0.45f, 0.7f, 1.0f, 0.95f);
    /// @brief 左上の板（字を載せる所）の、左上の隅からの位置、大きさ、色（暗い半透明）。
    constexpr Engine::Vector2 kUiPanelPosition(16.0f, -16.0f);
    constexpr Engine::Vector2 kUiPanelSize(320.0f, 96.0f);
    constexpr Engine::Vector4 kUiPanelColor(0.05f, 0.06f, 0.08f, 0.55f);
    /// @brief 右上のアイコンの、右上の隅からの真ん中の位置、Checker.png のどこを描くか（左上の暗いマスを含む 4 分の 1）、回す角度（度。左回り）。
    constexpr Engine::Vector2 kUiIconPosition(-96.0f, -96.0f);
    constexpr Engine::Vector4 kUiIconUvRect(0.0f, 0.0f, 0.5f, 0.5f);
    constexpr float kUiIconRotationDegrees = 15.0f;
    /// @brief 字（UiText）の字体（Windows のシステムのフォント。無い PC では字が出ない）。
    constexpr const wchar_t* kUiFontFamily = L"Yu Gothic UI";
    /// @brief 上の真ん中の題名の、上の端からの位置、四角の大きさ、字の大きさ、黒の縁取りの太さ。
    constexpr Engine::Vector2 kUiTitlePosition(0.0f, -20.0f);
    constexpr Engine::Vector2 kUiTitleSize(800.0f, 56.0f);
    constexpr float kUiTitleFontSize = 40.0f;
    constexpr float kUiTitleOutlineWidth = 3.0f;
    /// @brief ボタンの字の大きさ。
    constexpr float kUiButtonFontSize = 24.0f;
    /// @brief 板の字の、板の内側の余白と字の大きさ。文は、禁則が無ければ 2 行目の頭が「、」になる長さにしてある（禁則で「で、」から始まる）。
    constexpr float kUiPanelTextMargin = 12.0f;
    constexpr float kUiPanelFontSize = 20.0f;

    /// @brief 形の見本の大きさ（球の半径、円柱の半径と高さ、トーラスの輪と管の半径）。
    constexpr float kSampleSphereRadius = 0.25f;
    constexpr float kSampleCylinderRadius = 0.2f;
    constexpr float kSampleCylinderHeight = 0.5f;
    constexpr float kSampleTorusMajorRadius = 0.25f;
    constexpr float kSampleTorusMinorRadius = 0.08f;

    /// @brief 形の見本の位置（どれも地面の面 y = -2.75 の上に置く）。
    /// @note  人形と右の床の間の、カプセルの下の空いている所に、左から球、トーラス、円柱の順に並べる（背の低いトーラスを、カプセルの下の端の真下に置く）。
    ///        読み込んだときの視点で、手前の球の並びより上（z を 0.45 まで奥にして、手前の球に下の方が隠れないようにする。真ん中のトーラスは、真ん中の
    ///        Toon の球の輪郭線の後ろに入らないように 0.65 にする）、カプセルの下の端より下に見え、
    ///        Debug 構成でも、左の階層の窓と右のインスペクターの窓に隠れない。投げる立方体の道と、右の床の下（x 1.3 から）から離れている。
    ///        子の立方体は、回る道の手前の側で見本の上を通るので、そのときだけ重なって見えることがある。円柱は親の立方体の影に入るので、
    ///        トゥーンの暗い端の色に見える（Toon の影の見え方）。
    constexpr Engine::Vector3 kSampleSpherePosition(-0.8f, -2.75f + kSampleSphereRadius, 0.45f);
    constexpr Engine::Vector3 kSampleTorusPosition(0.0f, -2.75f + kSampleTorusMinorRadius, 0.65f);
    constexpr Engine::Vector3 kSampleCylinderPosition(0.8f, -2.75f + kSampleCylinderHeight * 0.5f, 0.45f);

    /// @brief 形の見本の色と、円柱の輪郭線の色と太さ、トーラスを回す速さ（1 秒あたりの度）。
    constexpr Engine::Vector4 kSampleSphereColor(0.6f, 0.85f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kSampleCylinderColor(1.0f, 0.85f, 0.4f, 1.0f);
    constexpr Engine::Vector4 kSampleCylinderOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr float kSampleCylinderOutlineSize = 1.5f;
    constexpr Engine::Vector4 kSampleTorusColor(0.95f, 0.65f, 0.9f, 1.0f);
    constexpr float kSampleTorusSpinDegrees = 30.0f;

    /// @brief 人形のコードのポーズ: 左腕を上げる角度（Z の周りの度。このフレームワークの軸では、左腕（-X の側）を上げるのは負の角度。
    ///        MMD の Z +60 度に当たる）と、右ひざを曲げる角度（X の周りの度。正の角度で、すねが後ろ（-Z）へ曲がる。右ひざD が付与でついてくる）。
    constexpr float kPmxDollLeftArmRaiseDegrees = -60.0f;
    constexpr float kPmxDollRightKneeBendDegrees = 60.0f;

    /// @brief 人形の BoneSwing の 1 往復の秒数。
    constexpr float kPmxDollSwingPeriod = 2.0f;

    /// @brief 人形の BoneSwing の振れ幅（片側の度）: 右腕は Z の周り（上下に振る）、頭は Y の周り（左右に回す）、左足は X の周り（前後に振る。
    ///        左足D が付与でついてくる）。
    constexpr float kPmxDollRightArmSwingDegrees = 30.0f;
    constexpr float kPmxDollHeadSwingDegrees = 30.0f;
    constexpr float kPmxDollLeftLegSwingDegrees = 25.0f;

    /// @brief 粒の見本の位置（火花と煙の出す所）。回る親の立方体の上の奥の、格子の立方体とガラスの組の間の空いている所に置く
    ///        （煙が昇っても、ガラスの組と重ならない）。
    constexpr Engine::Vector3 kSparksPosition(-0.6f, 1.0f, 2.5f);
    constexpr Engine::Vector3 kSmokePosition(0.6f, 0.8f, 2.5f);

    /// @brief 火花の色（始めも終わりも橙。終わりは A 0）。加算なので、粒が重なる所は白に近くなる。
    ///        G を 0.3 前後に抑えるのは、明るい背景の上で 1 粒の G が 1 を超えて白く切れないようにするため。B を 0 にし、終わりを赤に
    ///        しないのは、背景（空の地面の色）の青みで薄くなった粒が桃色に見えないようにするため（ブルームの後の、火花に寄った絵で決めた）。
    constexpr Engine::Vector4 kSparksStartColor(1.0f, 0.3f, 0.0f, 0.8f);
    constexpr Engine::Vector4 kSparksEndColor(1.0f, 0.35f, 0.0f, 0.0f);

    /// @brief 煙の色（灰色の A 0.5 から A 0 へ）。
    constexpr Engine::Vector4 kSmokeStartColor(0.3f, 0.3f, 0.33f, 0.5f);
    constexpr Engine::Vector4 kSmokeEndColor(0.45f, 0.45f, 0.48f, 0.0f);

#if ENGINE_DEBUG_TOOLS
    /// @brief 右の床の上の面に積む格子の幅、分ける数、色（Update から積んだ線も、そのフレームに描かれることの確認）。
    constexpr float kGridSize = 2.0f;
    constexpr int kGridDivisionCount = 4;
    constexpr Engine::Vector4 kGridColor(1.0f, 1.0f, 1.0f, 1.0f);
#endif

    /// @brief box を元の位置に戻し、止めてから落とし直す。
    void DropStackBox(Engine::GameObject& box, const Engine::Vector3& position) {
        box.GetTransform().SetWorldPosition(position);
        box.GetComponent<Engine::Rigidbody>().SetVelocity(Engine::Vector3::Zero());
    }

    /// @brief cube を投げ始めの位置に戻し、投げ上げる速度を与える。
    void ThrowCube(Engine::GameObject& cube) {
        cube.GetTransform().SetWorldPosition(kThrowStartPosition);
        cube.GetComponent<Engine::Rigidbody>().SetVelocity(kThrowVelocity);
    }

    /// @brief カメラにブルーム（明るい所を周りへにじませるポストエフェクト）を掛ける。
    void ConfigureBloom(Engine::CameraComponent& camera) {
        camera.SetBloomEnabled(true);
        camera.SetBloomThreshold(kBloomThreshold);
        camera.SetBloomIntensity(kBloomIntensity);
    }

    /// @brief カメラの背景を、光の向きにそろった太陽のある空にする（地面の色は kSkyGroundColor。ほかの値は既定）。空のなだらかな所の 8 ビットの
    ///        縞を消すように、ディザも掛ける（トーンマップと FXAA は掛けない）。
    void ConfigureSky(Engine::GameObject& camera) {
        camera.AddComponent<Engine::SkyComponent>().SetGroundColor(kSkyGroundColor);
        camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    }
} // namespace

std::optional<DemoMeshes> DemoScene::TryCreateMeshes(Engine::GraphicsDevice& device) {
    DemoMeshes meshes;
    meshes.m_cube = Engine::CreateCubeMesh(device);
    meshes.m_capsule = Engine::CreateCapsuleMesh(device, kCapsuleRadius, kCapsuleHeight);
    meshes.m_plane = Engine::CreatePlaneMesh(device);
    meshes.m_sphere = Engine::CreateSphereMesh(device, kSampleSphereRadius);
    meshes.m_cylinder = Engine::CreateCylinderMesh(device, kSampleCylinderRadius, kSampleCylinderHeight);
    meshes.m_torus = Engine::CreateTorusMesh(device, kSampleTorusMajorRadius, kSampleTorusMinorRadius);
    for (const std::shared_ptr<Engine::Mesh>* mesh : { &meshes.m_cube, &meshes.m_capsule, &meshes.m_plane, &meshes.m_sphere, &meshes.m_cylinder, &meshes.m_torus }) {
        if (*mesh == nullptr) {
            return std::nullopt;
        }
    }
    return meshes;
}

DemoScene::DemoScene(DemoMeshes meshes, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader)
    : m_meshes(std::move(meshes)), m_litShader(std::move(litShader)), m_toonShader(std::move(toonShader)) {}

DemoScene::~DemoScene() = default;

void DemoScene::OnLoad() {
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(Engine::Vector3::Zero());
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(kClearColor);
    // マウスとキーボードでカメラを動かす（Release でも動く。操作は README の「カメラの操作」）。最初の注視点は原点（回る親の立方体）にする
    camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance(kCameraPosition.Length());
    // マウスの下へレイを打ち、当たった点と法線をデバッグの線で描く見本（カメラを動かす Component の後に付け、動かした後の行列で撃つ。README の「物理の問い合わせ」）
    camera.AddComponent<MouseRayProbe>();
    ConfigureBloom(camera.GetComponent<Engine::CameraComponent>());
    ConfigureSky(camera);

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(Engine::Vector3(0.5f, -1.0f, 0.3f), Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    Engine::GameObject& parentCube = CreateObject("ParentCube");
    Engine::MeshRenderer& renderer = parentCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    // 回るので、テクスチャの向き（左上のマスだけ暗い）とミップが見える
    auto material = std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(1.0f, 0.55f, 0.2f, 1.0f));
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture("Textures/Checker.png"));
    renderer.SetMaterial(std::move(material));
    parentCube.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(45.0f));
    // 内接する球の Trigger（デバッグの線で形を見る用。Trigger なので、ほかの物体を押し戻さない）
    Engine::Collider& parentCollider = parentCube.AddComponent<Engine::Collider>();
    parentCollider.SetSphere(0.5f);
    parentCollider.SetTrigger(true);

    Engine::GameObject& childCube = CreateChildCube(parentCube);
    CreateThrownCube();
    CreateTriggerGate();
    CreateStack();
    CreateTiltedCapsule();
    CreateMarkers();
    CreateLatticeCube();
    CreateGlassPair();
    CreateToonBalls();
    CreatePmxBall();
    CreatePmxDoll();
    CreateParticles();
    CreateAudioDemo(camera, childCube);
    CreateShadowGround();
    CreateShapeSamples();
    CreatePunctualLights();
    CreateUiDemo();
}

void DemoScene::OnUpdate([[maybe_unused]] float deltaTime) {
    // 投げた立方体: 下まで落ちたら、元の位置から投げ直す（落とすのは Rigidbody と PhysicsSystem）
    if (Engine::GameObject* thrownCube = Resolve(m_thrownCube)) {
        if (thrownCube->GetTransform().GetWorldPosition().y < kRespawnHeight) {
            ThrowCube(*thrownCube);
        }
    }

    // 積み重ねた箱: 床から落ちたら（インスペクターで動かしたときなど）、元の位置から落とし直す
    for (std::size_t i = 0; i < m_stackBoxes.size(); ++i) {
        if (Engine::GameObject* box = Resolve(m_stackBoxes[i])) {
            if (box->GetTransform().GetWorldPosition().y < kRespawnHeight) {
                DropStackBox(*box, kStackDropPositions[i]);
            }
        }
    }

    // Space: 短い効果音（GameObject の無い使い切りの音。Release でも鳴る）
    if (GetServices().GetInput().IsKeyPressed(Engine::Key::Space)) {
        GetServices().GetAudioSystem().PlayOneShot(m_beepSound);
    }

#if ENGINE_DEBUG_TOOLS
    // F1: デバッグの線を出す・消す
    const Engine::Input& input = GetServices().GetInput();
    Engine::DebugDraw& debugDraw = GetServices().GetDebugDraw();
    if (input.IsKeyPressed(Engine::Key::F1)) {
        debugDraw.SetEnabled(!debugDraw.IsEnabled());
    }
    // 右の床の上の面に格子を積む（OnDebugDraw でなく Update から積んだ線も、そのフレームに描かれる）
    const Engine::Vector3 floorTop(kFloorPosition.x, kFloorPosition.y + kFloorScale.y * 0.5f, kFloorPosition.z);
    debugDraw.Grid(floorTop, kGridSize, kGridDivisionCount, kGridColor);
#endif
}

Engine::GameObject& DemoScene::CreateChildCube(Engine::GameObject& parent) {
    Engine::GameObject& childCube = CreateObject("ChildCube");
    Engine::Transform& transform = childCube.GetTransform();
    transform.SetParent(&parent.GetTransform(), false);
    transform.SetLocalPosition(Engine::Vector3(1.8f, 0.0f, 0.0f));
    transform.SetLocalScale(Engine::Vector3(0.4f, 0.4f, 0.4f));
    Engine::MeshRenderer& renderer = childCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.25f, 0.6f, 1.0f, 1.0f)));
    childCube.AddComponent<Spinner>(Engine::Vector3::Right(), Engine::Math::ToRadians(180.0f));
    // メッシュと同じ大きさの箱の Trigger（回る箱の線が、メッシュの辺と重なり続けるかの確認用）。
    // 静的な Collider にすると、床の左端に寄せた積み重ねの 3 段目が通り道に入り、回る箱に押されるので Trigger にする
    childCube.AddComponent<Engine::Collider>().SetTrigger(true);
    return childCube;
}

void DemoScene::CreateThrownCube() {
    Engine::GameObject& thrownCube = CreateObject("ThrownCube");
    thrownCube.GetTransform().SetLocalScale(Engine::Vector3(0.5f, 0.5f, 0.5f));
    Engine::MeshRenderer& renderer = thrownCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.35f, 0.85f, 0.4f, 1.0f)));
    thrownCube.AddComponent<Engine::Rigidbody>();
    thrownCube.AddComponent<Engine::Collider>();
    ThrowCube(thrownCube);
    m_thrownCube = thrownCube.GetHandle();
}

void DemoScene::CreateTriggerGate() {
    Engine::GameObject& gate = CreateObject("TriggerGate");
    gate.GetTransform().SetLocalPosition(kGatePosition);
    gate.GetTransform().SetLocalScale(kGateScale);
    // 色を変えるので、この板だけの Material にする
    const auto material = std::make_shared<Engine::Material>(m_litShader, kGateIdleColor);
    Engine::MeshRenderer& renderer = gate.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(material);
    // Rigidbody は付けない（静的な Trigger）。Rigidbody を持つ投げた立方体とだけ組になる
    gate.AddComponent<Engine::Collider>().SetTrigger(true);
    gate.AddComponent<TriggerIndicator>(material, kGateIdleColor, kGateActiveColor);
}

void DemoScene::CreateStack() {
    // 床: Rigidbody を付けないので静的。箱を押し戻すが、自分は動かない
    Engine::GameObject& floor = CreateObject("StackFloor");
    floor.GetTransform().SetLocalPosition(kFloorPosition);
    floor.GetTransform().SetLocalScale(kFloorScale);
    Engine::MeshRenderer& floorRenderer = floor.AddComponent<Engine::MeshRenderer>();
    floorRenderer.SetMesh(m_meshes.m_cube);
    floorRenderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.55f, 0.55f, 0.6f, 1.0f)));
    floor.AddComponent<Engine::Collider>();

    // 箱: 少しずつ高さを変えて落とすと、床の上に積み重なる
    const auto material = std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.85f, 0.35f, 0.35f, 1.0f));
    // 親の立方体と同じテクスチャ（2 回目の LoadTexture は、ファイルを読み直さずに同じ Texture を返す）
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture("Textures/Checker.png"));
    static_assert(std::size(kStackDropPositions) == kStackBoxCount, "Each stack box needs a drop position.");
    for (std::size_t i = 0; i < m_stackBoxes.size(); ++i) {
        Engine::GameObject& box = CreateObject("StackBox");
        box.GetTransform().SetLocalScale(Engine::Vector3(kStackBoxSize, kStackBoxSize, kStackBoxSize));
        Engine::MeshRenderer& renderer = box.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(m_meshes.m_cube);
        renderer.SetMaterial(material);
        box.AddComponent<Engine::Rigidbody>();
        box.AddComponent<Engine::Collider>();
        DropStackBox(box, kStackDropPositions[i]);
        m_stackBoxes[i] = box.GetHandle();
    }
}

void DemoScene::CreateTiltedCapsule() {
    // Rigidbody を付けない静的な Collider（何も通らない場所に置く）。同じ半径と高さで作ったカプセルの Mesh を付けるので、
    // Debug 構成のデバッグの線（Collider の形）が、面に沿って重なる
    Engine::GameObject& capsule = CreateObject("TiltedCapsule");
    capsule.GetTransform().SetLocalPosition(kCapsulePosition);
    capsule.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kCapsuleTiltDegrees)));
    capsule.AddComponent<Engine::Collider>().SetCapsule(kCapsuleRadius, kCapsuleHeight);
    Engine::MeshRenderer& renderer = capsule.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_capsule);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, kCapsuleColor));
}

void DemoScene::CreateMarkers() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 1 つ目は .mtl の色のまま（体は Checker、鼻は橙、台は灰）。止めたまま、前（鼻。モデルの +Z）を、読み込んだときのカメラの位置へ向ける
    // （同じ高さの点を向くので傾かない。カメラを動かしても向きは変わらない）
    Engine::GameObject& marker = CreateModelObject("Marker", kMarkerPosition, assets.LoadModel(kMarkerModelPath, m_litShader));
    marker.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, kMarkerPosition.y, kCameraPosition.z));
    // C キーで、跳ねて 1 回転する（コルーチンの見本。押すまで何もしない）
    marker.AddComponent<HopSequence>();
    // 2 つ目は鼻の色と発光を変える（LoadModel は呼ぶたびに Material を作るので、1 つ目は変わらない。.obj は読み直さず、同じ Mesh が返る）。
    // 回して、横と後ろの面も見せる。鼻は光らせて、ブルームの暈を見せる（発光の見本。止まった Marker の橙の鼻は光らない）
    Engine::Model spinningModel = assets.LoadModel(kMarkerModelPath, m_litShader);
    if (Engine::Material* nose = spinningModel.FindMaterial("Nose")) {
        nose->SetBaseColor(kSpinningMarkerNoseColor);
        nose->SetEmissionStrength(kSpinningMarkerNoseEmission); // 鼻の色 × 強さ を足す（マスクは既定の None で、鼻の全体が光る）
    }
    Engine::GameObject& spinning = CreateModelObject("SpinningMarker", kSpinningMarkerPosition, std::move(spinningModel));
    spinning.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(30.0f));
}

Engine::GameObject& DemoScene::CreateModelObject(std::string name, const Engine::Vector3& position, Engine::Model model) {
    Engine::GameObject& object = CreateObject(std::move(name));
    object.GetTransform().SetLocalPosition(position);
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));           // 同じ .obj（.pmx）を読んだ物どうしで同じ Mesh
    renderer.SetMaterials(std::move(model.m_materials)); // Material は物ごと（サブメッシュの順）
    return object;
}

void DemoScene::CreateLatticeCube() {
    Engine::GameObject& latticeCube = CreateObject("LatticeCube");
    latticeCube.GetTransform().SetLocalPosition(kLatticeCubePosition);
    auto material = std::make_shared<Engine::Material>(m_litShader, kLatticeCubeColor);
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLatticeTexturePath));
    // 穴（アルファ 0）の画素を捨て、裏の面も描く。穴から、奥の面の内側が見える
    material->SetAlphaMode(Engine::AlphaMode::Cutout);
    material->SetDoubleSided(true);
    Engine::MeshRenderer& renderer = latticeCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(std::move(material));
    // 回して、奥の面の内側が、穴の向こうで動いて見えるようにする
    latticeCube.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(30.0f));
}

void DemoScene::CreateGlassPair() {
    // 空の親を回すと、2 つの箱が親の周りを回り、カメラから見た前後が入れ替わる（透明の物は、カメラから遠い順に描く）
    Engine::GameObject& glassPair = CreateObject("GlassPair");
    glassPair.GetTransform().SetLocalPosition(kGlassPairPosition);
    glassPair.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGlassPairSpinDegrees));
    CreateGlassBox(glassPair, "RedGlass", kGlassBoxOffset, kGlassRedColor);
    CreateGlassBox(glassPair, "BlueGlass", -kGlassBoxOffset, kGlassBlueColor);
}

void DemoScene::CreateGlassBox(Engine::GameObject& parent, std::string name, const Engine::Vector3& localPosition, const Engine::Vector4& color) {
    Engine::GameObject& box = CreateObject(std::move(name));
    Engine::Transform& transform = box.GetTransform();
    transform.SetParent(&parent.GetTransform(), false);
    transform.SetLocalPosition(localPosition);
    transform.SetLocalScale(Engine::Vector3(kGlassBoxSize, kGlassBoxSize, kGlassBoxSize));
    Engine::MeshRenderer& renderer = box.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    // A を 1 より小さくするだけで透ける（AlphaMode は既定の Opaque のまま。A が 1 未満なら、RenderQueue が透明の列に積む）
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, color));
}

void DemoScene::CreateToonBalls() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 左: 比べるための Lit の球（同じ形と色で、ランバートの陰）
    Engine::Model litModel = assets.LoadModel(kToonBallModelPath, m_litShader);
    if (Engine::Material* body = litModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallColor);
        body->SetSpecularEnabled(true); // やわらかい反射（Lit でも効く。LoadModel は .mtl の Ks と Ns を読まず、やわらかさは .mtl に無いので、Game のコードで入れる）
        body->SetSpecularColor(kLitBallSpecularColor);
        body->SetSpecularPower(kLitBallSpecularPower);
        body->SetSpecularSoftness(kLitBallSpecularSoftness);
    }
    CreateModelObject("LitBall", kLitBallPosition, std::move(litModel));

    // 真ん中と右: Toon の球。トゥーン、スフィア、輪郭線は .mtl に無いので、FindMaterial で探して入れる
    // （同じ .obj は読み直さず、同じ Mesh が返る。Material は LoadModel を呼ぶたびに作るので、物ごとに値を変えられる）
    const std::shared_ptr<Engine::Texture> toonRamp = assets.LoadTexture(kToonRampTexturePath);
    Engine::Model toonModel = assets.LoadModel(kToonBallModelPath, m_toonShader);
    if (Engine::Material* body = toonModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallColor);
        body->SetToonTexture(toonRamp);                                    // 光の反対側にだけ影を付ける
        body->SetSphereTexture(assets.LoadTexture(kSphereRimTexturePath)); // 縁の光を足す
        body->SetSphereMode(Engine::SphereMode::Add);
        body->SetOutlineEnabled(true); // 輪郭線も .mtl に無いので、Game のコードで入れる（OutlinePass が描く）
        body->SetOutlineColor(kToonBallOutlineColor);
        body->SetOutlineSize(kToonBallOutlineSize);
    }
    CreateModelObject("ToonBall", kToonBallPosition, std::move(toonModel));

    Engine::Model softModel = assets.LoadModel(kToonBallModelPath, m_toonShader);
    if (Engine::Material* body = softModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallSoftColor);
        body->SetToonTexture(toonRamp);                                     // 2 つの球で同じ Texture
        body->SetSphereTexture(assets.LoadTexture(kSphereSoftTexturePath)); // やわらかい陰を掛ける
        body->SetSphereMode(Engine::SphereMode::Multiply);
        body->SetOutlineEnabled(true);
        body->SetOutlineColor(kToonBallSoftOutlineColor);
        body->SetOutlineSize(kToonBallSoftOutlineSize);
        body->SetSpecularEnabled(true); // 光の側に段の付いた白い反射（加算のスフィアが無いので、二重に光らない）
        body->SetSpecularColor(kToonBallSoftSpecularColor);
        body->SetSpecularPower(kToonBallSoftSpecularPower);
        body->SetSpecularSoftness(kToonBallSoftSpecularSoftness);
        body->SetRimEnabled(true); // 視線と平行に近い縁の光
        body->SetRimColor(kToonBallSoftRimColor);
        body->SetRimPower(kToonBallSoftRimPower);
        body->SetRimSoftness(kToonBallSoftRimSoftness);
    }
    CreateModelObject("ToonBallSoft", kToonBallSoftPosition, std::move(softModel));
}

void DemoScene::CreatePmxBall() {
    // Toon のシェーダーを渡して読むだけで、.pmx の材質の値（色、トゥーン、スフィアとモード、輪郭線）が Material に入る（Game のコードで
    // 値を入れない）。材質の名前は PMX の日本語の名前（UTF-8）なので、直すなら FindMaterial("本体") のように探す
    CreateModelObject("PmxBall", kPmxBallPosition, GetServices().GetAssetManager().LoadModel(kPmxBallModelPath, m_toonShader));
}

void DemoScene::CreatePmxDoll() {
    // PMX の Mesh は骨の表とモーフの表も持つ。Animator に同じ骨の表を渡すと、同じ GameObject の MeshRenderer が、Animator の行でスキンして描く
    // （Animator が無いか、骨の表が違えば、スキンせずに描く）。同じモーフの表も渡すと、SetMorphWeight で置いた重みで、頂点モーフ（差分）と
    // 材質モーフ（Material の色）が当たる
    Engine::Model model = GetServices().GetAssetManager().LoadModel(kPmxDollModelPath, m_toonShader);
    // 人形の手足と頭は箱の形（面ごとの法線）なので、頂点の法線で押すと、角で輪郭線の殻が割れる。全部の材質の輪郭線を、同じ位置の頂点の法線を
    // 平均した向きで押し出す（Material の既定の on と同じだが、見本として Game のコードでも明示する。材質の名前に頼らず、全部に入れる）
    for (const std::shared_ptr<Engine::Material>& material : model.m_materials) {
        if (material != nullptr) {
            material->SetOutlineAveragedNormalsEnabled(true);
        }
    }
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh != nullptr ? model.m_mesh->FindSkeleton() : nullptr;
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh != nullptr ? model.m_mesh->FindMorphs() : nullptr;
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh != nullptr ? model.m_mesh->FindPhysics() : nullptr;
    Engine::GameObject& doll = CreateModelObject("PmxDoll", kPmxDollPosition, std::move(model));
    // モデルの前（+Z）を、読み込んだときのカメラの位置へ向ける（同じ高さの点を向くので傾かない。カメラを動かしても向きは変わらない）
    doll.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, kPmxDollPosition.y, kCameraPosition.z));
    Engine::Animator& animator = doll.AddComponent<Engine::Animator>();
    animator.SetSkeleton(std::move(skeleton));
    // モーフの表は骨の表の次に渡す（重みは全部 0 で始まる。ここでは重みを置かない。まばたきと赤面は、後で付けるモーションのモーフのキーが動かす）
    animator.SetMorphs(std::move(morphs));
    // 剛体とジョイントの表は骨の表の後に渡す。Animator が LateUpdate で、物ごとの小さな世界で揺らす（髪の房とスカートは、モーション、BoneSwing、
    // コードのポーズで動いた骨に付いて揺れる。房とスカートの骨では、物理の結果が置いた値に勝つ。ほかの物とゲームの物理には当たらない）
    animator.SetPhysics(std::move(physics));
    // 人形の脚は FK のポーズ（右ひざの曲げ、BoneSwing の左足、モーションの左ひざ）で動かすので、足ＩＫ は解かない
    // （解くと、足首が足ＩＫ（休みの姿勢の足首の位置）に引き戻され、ひざの曲げと脚の振りが消える。SetSkeleton は IK を全部 on に戻すので、その後に書く）
    for (const std::string_view ikName : { "左足ＩＫ", "右足ＩＫ" }) {
        if (const std::optional<std::uint32_t> ik = animator.TryGetBoneIndex(ikName)) {
            animator.SetIkEnabled(*ik, false);
        }
    }
    // コードの静かなポーズ（骨は日本語の名前（UTF-8）で探す。角度はこのフレームワークの軸）
    if (const std::optional<std::uint32_t> leftArm = animator.TryGetBoneIndex("左腕")) {
        animator.SetBoneRotation(*leftArm, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kPmxDollLeftArmRaiseDegrees)));
    }
    if (const std::optional<std::uint32_t> rightKnee = animator.TryGetBoneIndex("右ひざ")) {
        animator.SetBoneRotation(*rightKnee, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kPmxDollRightKneeBendDegrees)));
    }
    // ほかの骨は、Game の Component が時間で揺らす（ポーズは Update で置き、Animator が LateUpdate で計算する）
    std::vector<BoneSwing::Swing> swings = {
        { "右腕", Engine::Vector3::Forward(), Engine::Math::ToRadians(kPmxDollRightArmSwingDegrees) },
        { "頭", Engine::Vector3::Up(), Engine::Math::ToRadians(kPmxDollHeadSwingDegrees) },
        { "左足", Engine::Vector3::Right(), Engine::Math::ToRadians(kPmxDollLeftLegSwingDegrees) },
    };
    doll.AddComponent<BoneSwing>(std::move(swings), kPmxDollSwingPeriod);
    // VMD のモーションのキーのある骨は、Animator が LateUpdate の最初にモーションの値で置き換える（キーの無い骨は、上のコードと BoneSwing の値のまま）。
    // キーのあるモーフ（まばたきと赤面）の重みも、同じくモーションの値にする。時刻は Time の倍率を掛けた deltaTime で進む（読めなければ LoadMotion が
    // Error を出し、nullptr を渡すと何も付かない）
    std::shared_ptr<const Engine::MotionClip> motion = GetServices().GetAssetManager().LoadMotion(kPmxDollMotionPath);
    animator.SetMotion(motion);
    animator.SetMotionLooping(true);
    animator.PlayMotion();
    // インスペクター（Debug 構成）の MotionSwitcher の欄で、モーションを「なし」と行き来させ、CrossFadeMotion で混ぜて切り替える（0 番は上で付けた
    // モーション。付けたときは切り替えないので、起動したときの絵は変わらない）
    std::vector<MotionSwitcher::Choice> choices = { { "PmxDollWave", std::move(motion) }, { "なし", nullptr } };
    doll.AddComponent<MotionSwitcher>(std::move(choices), 0, kPmxDollMotionFadeSeconds);
}

void DemoScene::CreateParticles() {
    // 火花: 上へ細く噴き、重力で落ちながら小さく暗くなる（加算。重なった所が明るい）
    Engine::GameObject& sparks = CreateObject("Sparks");
    sparks.GetTransform().SetLocalPosition(kSparksPosition);
    Engine::ParticleEmitter& sparksEmitter = sparks.AddComponent<Engine::ParticleEmitter>();
    sparksEmitter.SetEmissionRate(60.0f);
    sparksEmitter.SetLifetime(0.6f, 1.0f);
    sparksEmitter.SetSpeed(2.0f, 3.0f);
    sparksEmitter.SetConeAngle(Engine::Math::ToRadians(20.0f));
    sparksEmitter.SetSpawnRadius(0.02f);
    sparksEmitter.SetAcceleration(Engine::Vector3(0.0f, -9.8f, 0.0f));
    sparksEmitter.SetDamping(0.5f);
    sparksEmitter.SetStartSize(0.08f);
    sparksEmitter.SetEndSize(0.02f);
    sparksEmitter.SetStartColor(kSparksStartColor);
    sparksEmitter.SetEndColor(kSparksEndColor);
    sparksEmitter.SetMaxParticles(200);

    // 煙: ゆっくり昇りながら大きくなり、薄れて消える（アルファ。ParticlePass が遠い粒から描く）
    Engine::GameObject& smoke = CreateObject("Smoke");
    smoke.GetTransform().SetLocalPosition(kSmokePosition);
    Engine::ParticleEmitter& smokeEmitter = smoke.AddComponent<Engine::ParticleEmitter>();
    smokeEmitter.SetEmissionRate(8.0f);
    smokeEmitter.SetLifetime(2.5f, 3.5f);
    smokeEmitter.SetSpeed(0.3f, 0.5f);
    smokeEmitter.SetConeAngle(Engine::Math::ToRadians(15.0f));
    smokeEmitter.SetSpawnRadius(0.1f);
    smokeEmitter.SetAcceleration(Engine::Vector3(0.0f, 0.1f, 0.0f));
    smokeEmitter.SetStartSize(0.25f);
    smokeEmitter.SetEndSize(0.8f);
    smokeEmitter.SetStartColor(kSmokeStartColor);
    smokeEmitter.SetEndColor(kSmokeEndColor);
    smokeEmitter.SetBlendMode(Engine::ParticleBlendMode::AlphaBlend);
    smokeEmitter.SetMaxParticles(64);
}

void DemoScene::CreateAudioDemo(Engine::GameObject& camera, Engine::GameObject& humSource) {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 聞き手はカメラ（3D の音の左右と距離は、カメラの位置と向きで決まる）
    camera.AddComponent<Engine::AudioListener>();

    // BGM: BGM のバスで、ループで鳴らす（OnLoad の後の最初のフレームの OnStart で鳴り始める）
    Engine::GameObject& bgmPlayer = CreateObject("BgmPlayer");
    Engine::AudioSource& bgm = bgmPlayer.AddComponent<Engine::AudioSource>();
    bgm.SetClip(assets.LoadSound(kDemoBgmPath));
    bgm.SetBus(Engine::AudioBus::Music);
    bgm.SetVolume(0.3f);
    bgm.SetLooping(true);
    bgm.SetPlayOnStart(true);

    // うなり: 回る子の立方体から 3D で鳴らす（1 m までは減らず、20 m で聞こえなくなる）
    Engine::AudioSource& hum = humSource.AddComponent<Engine::AudioSource>();
    hum.SetClip(assets.LoadSound(kDemoHumPath));
    hum.SetVolume(0.6f);
    hum.SetLooping(true);
    hum.SetSpatial(true);
    hum.SetDistanceRange(1.0f, 20.0f);
    hum.SetPlayOnStart(true);

    // Space の効果音（OnUpdate で AudioSystem::PlayOneShot に渡す）
    m_beepSound = assets.LoadSound(kDemoBeepPath);
}

void DemoScene::CreateShapeSamples() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const std::shared_ptr<Engine::Texture> checker = assets.LoadTexture("Textures/Checker.png");

    // 球: 市松の左上の暗いマスで、UV の向きが分かる（継ぎ目は +Z の奥の側）
    Engine::GameObject& sphere = CreateObject("SampleSphere");
    sphere.GetTransform().SetLocalPosition(kSampleSpherePosition);
    Engine::MeshRenderer& sphereRenderer = sphere.AddComponent<Engine::MeshRenderer>();
    sphereRenderer.SetMesh(m_meshes.m_sphere);
    auto sphereMaterial = std::make_shared<Engine::Material>(m_litShader, kSampleSphereColor);
    sphereMaterial->SetBaseColorTexture(checker);
    sphereRenderer.SetMaterial(std::move(sphereMaterial));

    // 円柱: Toon と輪郭線。側面はなめらかにつながるが、蓋の縁は法線が分かれる。輪郭線を平均した法線で押し出すので、蓋の縁でも殻が割れない
    // （off にすると、そこで殻が割れ、見る向きによっては線が欠ける。README の「基本形状」）
    Engine::GameObject& cylinder = CreateObject("SampleCylinder");
    cylinder.GetTransform().SetLocalPosition(kSampleCylinderPosition);
    Engine::MeshRenderer& cylinderRenderer = cylinder.AddComponent<Engine::MeshRenderer>();
    cylinderRenderer.SetMesh(m_meshes.m_cylinder);
    auto cylinderMaterial = std::make_shared<Engine::Material>(m_toonShader, kSampleCylinderColor);
    cylinderMaterial->SetToonTexture(assets.LoadTexture(kToonRampTexturePath));
    cylinderMaterial->SetOutlineEnabled(true);
    cylinderMaterial->SetOutlineColor(kSampleCylinderOutlineColor);
    cylinderMaterial->SetOutlineSize(kSampleCylinderOutlineSize);
    cylinderMaterial->SetOutlineAveragedNormalsEnabled(true);
    cylinderRenderer.SetMaterial(std::move(cylinderMaterial));

    // トーラス: ゆっくり回し、u の継ぎ目（+Z の側）と市松の流れが見えるようにする
    Engine::GameObject& torus = CreateObject("SampleTorus");
    torus.GetTransform().SetLocalPosition(kSampleTorusPosition);
    Engine::MeshRenderer& torusRenderer = torus.AddComponent<Engine::MeshRenderer>();
    torusRenderer.SetMesh(m_meshes.m_torus);
    auto torusMaterial = std::make_shared<Engine::Material>(m_litShader, kSampleTorusColor);
    torusMaterial->SetBaseColorTexture(checker);
    torusRenderer.SetMaterial(std::move(torusMaterial));
    torus.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kSampleTorusSpinDegrees));
}

void DemoScene::CreatePunctualLights() {
    // 点光源: Transform の位置から全部の向きへ、届く範囲まで光る（Lit はランバート、Toon はトゥーンのランプで陰が付く。影は落とさない）
    Engine::GameObject& pointObject = CreateObject("PointLight");
    pointObject.GetTransform().SetLocalPosition(kPointLightPosition);
    Engine::LightComponent& point = pointObject.AddComponent<Engine::LightComponent>();
    point.SetType(Engine::LightType::Point);
    point.SetColor(kPointLightColor);
    point.SetIntensity(kPointLightIntensity);
    point.SetRange(kPointLightRange);

    // スポット: 前（+Z）の向きの円錐へ光る。照らす先へ向ける（ほぼ真下なので、上の向きの手がかりは +Z にする）
    Engine::GameObject& spotObject = CreateObject("SpotLight");
    spotObject.GetTransform().SetLocalPosition(kSpotLightPosition);
    spotObject.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSpotLightTarget - kSpotLightPosition, Engine::Vector3(0.0f, 0.0f, 1.0f)));
    Engine::LightComponent& spot = spotObject.AddComponent<Engine::LightComponent>();
    spot.SetType(Engine::LightType::Spot);
    spot.SetColor(kSpotLightColor);
    spot.SetIntensity(kSpotLightIntensity);
    spot.SetRange(kSpotLightRange);
    spot.SetSpotAngle(Engine::Math::ToRadians(kSpotLightAngleDegrees));
    spot.SetSpotInnerAngle(Engine::Math::ToRadians(kSpotLightInnerAngleDegrees));
}

void DemoScene::CreateUiDemo() {
    // 画面に重ねる 2D の四角（UiImage）。置き方の単位は基準の解像度（Scene の UI の設定。既定の 1280 × 720）の画素で、y は上向き。
    // 窓の大きさが変わると、画面の端へのアンカーを保ったまま、同じ倍率で拡大する（README の「2D / UI（画面の画像）」）
    // 下の帯: アンカーの最小と最大を左下と右下にして、下の端に横いっぱいに伸ばす
    Engine::GameObject& bar = CreateObject("UiBottomBar");
    Engine::UiImage& barImage = bar.AddComponent<Engine::UiImage>();
    barImage.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 0.0f));
    barImage.SetPivot(Engine::Vector2(0.5f, 0.0f));
    barImage.SetSizeDelta(Engine::Vector2(0.0f, kUiBottomBarHeight));
    barImage.SetColor(kUiBottomBarColor);

    // 字（UiText）の字体。システムの Yu Gothic UI を読む（無い PC では LoadFont が Error を出して nullptr を返し、字は出ない。ほかの UI は動く）
    const std::shared_ptr<Engine::Font> font = GetServices().GetAssetManager().LoadFont(kUiFontFamily);

    // 左上の板と、その中の字（同じ GameObject。下のボタンで、GameObject ごと出し入れする）
    Engine::GameObject& panel = CreateObject("UiPanel");
    Engine::UiImage& panelImage = panel.AddComponent<Engine::UiImage>();
    panelImage.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(0.0f, 1.0f));
    panelImage.SetPivot(Engine::Vector2(0.0f, 1.0f));
    panelImage.SetAnchoredPosition(kUiPanelPosition);
    panelImage.SetSizeDelta(kUiPanelSize);
    panelImage.SetColor(kUiPanelColor);
    // 板の内側に余白を空けて、折り返しと禁則の見本の文を置く（層の中の順を 1 にして、板より上に描く）
    Engine::UiText& panelText = panel.AddComponent<Engine::UiText>();
    panelText.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(0.0f, 1.0f));
    panelText.SetPivot(Engine::Vector2(0.0f, 1.0f));
    panelText.SetAnchoredPosition(kUiPanelPosition + Engine::Vector2(kUiPanelTextMargin, -kUiPanelTextMargin));
    panelText.SetSizeDelta(kUiPanelSize - Engine::Vector2(kUiPanelTextMargin * 2.0f, kUiPanelTextMargin * 2.0f));
    panelText.SetFont(font);
    panelText.SetFontSize(kUiPanelFontSize);
    panelText.SetText(L"この左上の暗い板です。下のボタンで、この板と字を出し入れします。");
    panelText.SetOrderInLayer(1);

    // 帯の上の真ん中のボタン（層の中の順を 1 にして、帯より上に描く）。左クリックで、左上の板と字を出し入れする（UiToggleButton）
    Engine::GameObject& button = CreateObject("UiButton");
    Engine::UiImage& buttonImage = button.AddComponent<Engine::UiImage>();
    buttonImage.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    buttonImage.SetPivot(Engine::Vector2(0.5f, 0.0f));
    buttonImage.SetAnchoredPosition(kUiButtonPosition);
    buttonImage.SetSizeDelta(kUiButtonSize);
    buttonImage.SetColor(kUiButtonColor);
    buttonImage.SetOrderInLayer(1);
    button.AddComponent<UiToggleButton>(panel.GetHandle(), kUiButtonPressedColor);
    // ボタンの字: ボタンと同じ置き方の UiText（別の GameObject。層の中の順を 2 にして、ボタンより上に描く）を、真ん中と真ん中の揃えで置く
    Engine::GameObject& buttonLabel = CreateObject("UiButtonLabel");
    Engine::UiText& buttonText = buttonLabel.AddComponent<Engine::UiText>();
    buttonText.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    buttonText.SetPivot(Engine::Vector2(0.5f, 0.0f));
    buttonText.SetAnchoredPosition(kUiButtonPosition);
    buttonText.SetSizeDelta(kUiButtonSize);
    buttonText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    buttonText.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    buttonText.SetFont(font);
    buttonText.SetFontSize(kUiButtonFontSize);
    buttonText.SetText(L"板を出し入れ");
    buttonText.SetOrderInLayer(2);

    // 上の真ん中の題名: 白い字に黒の縁取り。折り返さない
    Engine::GameObject& title = CreateObject("UiTitle");
    Engine::UiText& titleText = title.AddComponent<Engine::UiText>();
    titleText.SetAnchors(Engine::Vector2(0.5f, 1.0f), Engine::Vector2(0.5f, 1.0f));
    titleText.SetPivot(Engine::Vector2(0.5f, 1.0f));
    titleText.SetAnchoredPosition(kUiTitlePosition);
    titleText.SetSizeDelta(kUiTitleSize);
    titleText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    titleText.SetWrapEnabled(false);
    titleText.SetFont(font);
    titleText.SetFontSize(kUiTitleFontSize);
    titleText.SetOutlineColor(Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f));
    titleText.SetOutlineWidth(kUiTitleOutlineWidth);
    titleText.SetText(L"DirectX11 Framework のデモ");

    // 右上のアイコン: Checker.png の左上の 4 分の 1 を、絵の画素の大きさのまま（SetNativeSize。倍率 1 の画面で 128 × 128）、少し回して置く
    Engine::GameObject& icon = CreateObject("UiIcon");
    Engine::UiImage& iconImage = icon.AddComponent<Engine::UiImage>();
    iconImage.SetTexture(GetServices().GetAssetManager().LoadTexture("Textures/Checker.png"));
    iconImage.SetUvRect(kUiIconUvRect);
    iconImage.SetAnchors(Engine::Vector2(1.0f, 1.0f), Engine::Vector2(1.0f, 1.0f));
    iconImage.SetNativeSize();
    iconImage.SetAnchoredPosition(kUiIconPosition);
    iconImage.SetRotation(Engine::Math::ToRadians(kUiIconRotationDegrees));
}

void DemoScene::CreateShadowGround() {
    // 描くだけの平面（物理の床ではないので、物は止まらない。投げる立方体の道は避けてある）。影を落とさず、受けるだけにする。
    // 平面は片面（+Y が表）なので、地面の下からは見えない
    Engine::GameObject& ground = CreateObject("ShadowGround");
    ground.GetTransform().SetLocalPosition(kShadowGroundPosition);
    ground.GetTransform().SetLocalScale(kShadowGroundScale);
    Engine::MeshRenderer& renderer = ground.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_plane);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, kShadowGroundColor));
    renderer.SetShadowCastingEnabled(false);
}
