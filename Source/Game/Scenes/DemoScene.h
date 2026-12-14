#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>

#include "Engine/Graphics/Model.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class GraphicsDevice;
    class Mesh;
    class Shader;
    class SoundClip;
} // namespace Engine

/// @brief DemoScene が使う、コードで作る形の Mesh（MeshPrimitives の関数で作る。GameMain が DemoScene::TryCreateMeshes で作って渡す）。
struct DemoMeshes {
    std::shared_ptr<Engine::Mesh> m_cube;     ///< 1 辺 1 の立方体（回る親子、投げる立方体、板、床、積む箱、格子の箱、ガラスの箱）
    std::shared_ptr<Engine::Mesh> m_capsule;  ///< 傾いたカプセル（Collider と同じ半径と高さ）
    std::shared_ptr<Engine::Mesh> m_plane;    ///< 1 辺 1 の平面（影の地面。Transform の大きさで伸ばす）
    std::shared_ptr<Engine::Mesh> m_sphere;   ///< 形の見本の球
    std::shared_ptr<Engine::Mesh> m_cylinder; ///< 形の見本の円柱
    std::shared_ptr<Engine::Mesh> m_torus;    ///< 形の見本のトーラス
};

/// @brief 動作確認用の Scene。見本ごとに 1 段落で書く（カメラ、物理、材質、人形、デバッグの線、マウスのレイ、音、粒、形の見本、影の地面、光、空、ポストエフェクト、UI の順）。
///        カメラ: MainCamera には Engine::SceneViewCameraController を付け（Release でも）、マウスとキーボードでカメラを動かせる。
///        最初の注視点は、原点の回る親の立方体で、その周りを子の立方体が回る（親子の Transform と Spinner で回す。物理ではない）。
///        物理: 左の小さな立方体は、Rigidbody で投げ上げられて落ちる。その通り道にある板は Trigger で、立方体が重なっている間だけ色が変わる。
///        右の床には箱が落ちて積み重なる。床から落ちた箱は、元の位置からまた落とす。
///        材質: 親の立方体と積む箱には、Assets/Textures/Checker.png を貼る。
///        奥の 2 つは Assets/Models/Marker/Marker.obj のモデル（前に鼻がある。色とテクスチャは Marker.mtl から読む）。
///        左は前を、読み込んだときのカメラの位置へ向け（カメラを動かしても向きは変わらない）、右は回る。右は鼻の色を変え、鼻を光らせる
///        （Material が物ごとに分かれる見本と、発光の見本。鼻の周りがブルームでにじむ。左の橙の鼻は光らない）。左は C キーで、跳ねて 1 回転する
///        （HopSequence。コルーチンの見本）。
///        左上の回る格子の箱は、Assets/Textures/Lattice.png（穴はアルファ 0）を貼った立方体で、Material を切り抜き（AlphaMode::Cutout）と
///        両面にする（穴から、奥の面の内側が見える。インスペクターで片面にすると奥の面が消え、Opaque にすると穴がふさがる）。
///        右上の 2 つのガラスの箱（赤と青）は、基本色の A を 0.4 にしただけの Material で、透明のパスで後ろの色と混ぜて描く。
///        空の親が回り、カメラから見た前後が入れ替わっても、手前の箱が奥の箱の上に混ざって見える（透明の物は、カメラから遠い順に描く）。
///        手前の下に並ぶ 3 つの球は、Assets/Models/ToonBall/ToonBall.obj のモデル（Mesh は共有し、Material は物ごと）。左は Lit で、
///        真ん中と右は Toon のシェーダーで描き、Assets/Textures/ToonRamp.png のトゥーン（光の反対側にだけ影）を付ける。
///        真ん中は縁の光の SphereRim.png をスフィアとして足し（Engine::SphereMode::Add）、右はやわらかい陰の SphereSoft.png を掛ける
///        （Engine::SphereMode::Multiply）。スフィアはビュー空間の法線で読むので、カメラを動かしても縁の光がついてくる。
///        真ん中の球には黒に近い輪郭線（太さ 1.5）を、右の球には紺の輪郭線（太さ 2.5）を付ける（OutlinePass が、法線の向きに押し出した
///        殻を描く）。右の球には、光の側の段の付いた白い反射と、縁の N·V のリムも付け（Material::SetSpecularEnabled、SetRimEnabled）、
///        左の Lit の球には、やわらかい反射を付ける（反射とリムは Lit でも Toon でも効く。加算のスフィアの真ん中の球には付けない）。
///        トゥーン、スフィア、輪郭線、リムは .mtl に無く、反射は .mtl の Ks と Ns を読まない（README の「簡易にしているところ（反射とリム）」）ので、
///        FindMaterial で探して Game のコードで入れる（その見本）。球は回さない。
///        その並びの左の球は、自作の Assets/Models/PmxBall/PmxBall.pmx を Toon のシェーダーで LoadModel したもの。上の半球の材質「本体」
///        （トゥーン、加算のスフィア、黒に近い輪郭線）と下の半球の材質「下」（色だけ違い、スフィアなし）の値は、.pmx から入る（Game のコードで
///        値を入れない見本。回さない）。
///        人形: PMX の球と Lit の球の上の人形は、自作の Assets/Models/PmxDoll/PmxDoll.pmx（骨 70 本、剛体 51、ジョイント 78）を Toon のシェーダーで
///        LoadModel し、Engine::Animator で骨を曲げて描く（MeshRenderer が、同じ GameObject の Animator の行でスキンする）。コードで左腕を上げ、
///        右ひざを曲げ、BoneSwing で右腕を上下に振り、頭を左右に回し、左足を前後に振る（脚の頂点は D 骨にだけ重みがあり、D 骨は回転の付与でついてくる）。
///        頭の左右の髪の房とひざ丈のスカートは、Animator が物理の表で揺らす（揺れものの見本）。4 つの材質の輪郭線は、LoadModel の後に Game のコードで
///        平均した法線で押し出す（Material::SetOutlineAveragedNormalsEnabled の既定の on と同じだが、見本として明示する。箱の形の手足、頭、髪の房の角でも、殻が割れず線がつながる）。
///        Debug 構成のインスペクターの MotionSwitcher の欄で、
///        人形のモーションを「なし」と行き来させ、Animator::CrossFadeMotion で混ぜて切り替えられる（混ぜの見本。起動したときは切り替えない）。
///        デバッグの線: Debug 構成では、Collider の形（親の立方体の球と子の立方体の箱は Trigger、真ん中の下の傾いたカプセルは静的な Collider で、
///        同じ半径と高さのカプセルの Mesh も付ける（線が面に沿って重なる））、Spinner の回す軸、右の床の上の格子、点光源の範囲の球とスポットの円錐（範囲の球との重なり）を、デバッグの線で描く
///        （線は、ガラスの箱の上にも出る）。
///        マウスのレイ: MainCamera の MouseRayProbe（Game の Component）が、毎フレームの LateUpdate でマウスの下へレイを打ち、Scene の Collider に当たった点と
///        法線を覚える（Ray::TryFromScreenPoint と TryRaycast の見本。100 m まで）。Debug 構成では、当たった点に小さな球と法線の短い線を描き、当たらなければ
///        20 m 先の終点に別の色の小さな球を描く（レイの線は、そのフレームのカメラの視線に重なって 1 点になるので描かない）。Trigger は既定で素通りする（真ん中の親の立方体の球）。
///        インスペクターの MouseRayProbe の「Trigger にも当てる」を on にすると当たる。Release では問い合わせるだけで、絵は変わらない。
///        音: 自作の Assets/Sounds/ の WAV。BgmPlayer が和音の BGM をループで鳴らし（BGM のバス）、親の周りを回る子の立方体が 3D のうなりを
///        ループで鳴らす（MainCamera の AudioListener で聞くので、カメラの左右を回るように聞こえる）。Space で短い効果音を鳴らす。
///        粒: 回る親の立方体の上の奥に、加算の火花（上へ細く噴き、重力で落ちながら小さく暗くなる）と、アルファの煙（大きくなりながら昇る）の
///        ParticleEmitter を置く。
///        形の見本: 人形と右の床の間の、カプセルの下の地面に、MeshPrimitives の関数で作った球（左。Checker.png、Lit）、トーラス（真ん中。
///        Checker.png、Lit。Spinner でゆっくり回し、継ぎ目と UV の流れが見える）、円柱（右。Toon、ToonRamp.png、黒に近い輪郭線。蓋の縁は法線が
///        分かれるが、輪郭線を平均した法線で押し出すので、殻が割れない（インスペクターで「輪郭線に平均した法線」を off にすると、蓋の縁で殻が割れ、
///        見る向きによっては線が欠ける））を並べる。形の Mesh は GameMain が作って渡す（Scene からは GraphicsDevice に届かないため）。
///        影の地面: 手前の球、人形、Marker、右の床の下に、影を受ける地面を敷く。描くだけの平面（MeshPrimitives の平面。片面）で、Collider は付けない（物理の床ではないので、
///        物は止まらない）。地面は影を落とさず、受けるだけにする。投げる立方体の落ちる左は避ける（立方体が地面を抜けて見えないように）。
///        光: 平行光源は Sun（LightComponent の既定の Directional）。手前の 3 つの球の少し上の前に橙の点光源（PointLight）を置き、球と地面を照らす。
///        人形の右手の側の影の地面の上に、青白いスポット（SpotLight）を上から向ける（どちらも影を落とさず、物を通り抜けて当たる。動かさない。値は
///        DemoScene.cpp の kPointLight* と kSpotLight*）。Lit と Toon の両方で、拡散と段の付いた反射に効く（右の Toon の球の反射に、点光源の光も出る）。
///        太陽より後に作るので、平行光源と空の太陽は Sun のまま。
///        空: MainCamera に Engine::SkyComponent を付け、背景を、光（Sun）の向きにそろった太陽のある空にする（地面の色は DemoScene.cpp の
///        kSkyGroundColor。ほかの値は既定）。読み込んだときの視点では、空は上の端の帯だけで、背景の大半は地平線より下の地面の色（カメラを上へ向けると
///        青い空が見える）。インスペクターで SkyComponent を止めると、背景の色（kClearColor）の 1 色に戻る。
///        ポストエフェクト: MainCamera にはブルームとディザを掛ける（ブルームの閾値と強さは DemoScene.cpp の kBloomThreshold と kBloomIntensity。
///        ディザは空のなだらかな所の 8 ビットの縞を消す）。回る Marker の光る鼻（発光）、火花と、白より明るい面（Toon の球のハイライトなど）が
///        周りへにじむ。煙は光らない。
///        UI: 画面に重ねる 2D の四角（Engine::UiImage）を 4 つ置く。下の端に横いっぱいに伸びる半透明の黒い帯、その上の真ん中の青いボタン、
///        左上の暗い板、右上の Assets/Textures/Checker.png の左上の 4 分の 1 を少し回したアイコン（値は DemoScene.cpp の kUi*）。
///        字（Engine::UiText。システムの Yu Gothic UI）を 3 つ置く。上の真ん中の黒い縁取りの題名、ボタンの上の「板を出し入れ」、左上の板の中の
///        折り返しと禁則の見本の文。
///        ボタンの UiToggleButton（Game の Component）が、左クリックで左上の板と字を出し入れする（押している間だけボタンが明るい。Alt + 左はカメラの
///        回り込みで、ボタンは反応しない）。UI はポストエフェクトの後に描くので、光らず、ディザも掛からない。Debug 構成では、左右にドッキングした
///        シーンの窓が左上の板の大半と右上のアイコンを隠す（「デバッグ」の窓の「シーンの窓」を外すと見える）。
/// @note  操作: Space で効果音を鳴らす。F1 でデバッグの線を出す・消す（Debug 構成）。カメラは MainCamera の SceneViewCameraController で動かす（右ドラッグで見回し、
///        右ボタン + W / S / A / D / Q / E で飛び、ホイールで寄り、中ドラッグで平行移動し、Alt + 左ドラッグで回り込み、Alt + 右ドラッグで寄る。
///        README の「カメラの操作」）。下の真ん中の UI のボタンを左クリックすると、左上の板と字を出し入れする。
class DemoScene final : public Engine::Scene {
public:
    /// @brief DemoScene が使う形の Mesh を作る（大きさは DemoScene.cpp の定数。Scene からは GraphicsDevice に届かないので、GameMain が呼んで渡す）。
    /// @return 1 つでも作れなければ std::nullopt（Error は MeshPrimitives と Mesh が出す）
    [[nodiscard]] static std::optional<DemoMeshes> TryCreateMeshes(Engine::GraphicsDevice& device);

    /// @param meshes     コードで作る形の Mesh（TryCreateMeshes で作り、GameMain から受け取る）
    /// @param litShader  標準の Lit シェーダー
    /// @param toonShader 標準の Toon シェーダー（手前の 2 つの Toon の球、PMX の球と人形、形の見本の円柱に使う）
    DemoScene(DemoMeshes meshes, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader);
    ~DemoScene() override;

private:
    void OnLoad() override;
    void OnUpdate(float deltaTime) override;

    /// @brief 親の下に、自分の軸の周りに回る子の立方体を作る。
    /// @return 作った子の立方体（音の見本で、うなりの AudioSource を付ける）
    Engine::GameObject& CreateChildCube(Engine::GameObject& parent);

    /// @brief Rigidbody と Collider を付けた立方体を作って投げ上げ、m_thrownCube に覚える。
    void CreateThrownCube();

    /// @brief 投げた立方体の通り道に、Trigger の板を作る（重なっている間だけ色が変わる）。
    void CreateTriggerGate();

    /// @brief 右の床（静的な Collider）と、その上に落として積み重ねる箱を作り、箱を m_stackBoxes に覚える。
    void CreateStack();

    /// @brief 傾けたカプセルの静的な Collider を作り、同じ半径と高さのカプセルの Mesh を付ける。
    void CreateTiltedCapsule();

    /// @brief Assets/Models/Marker/Marker.obj のモデルを LoadModel で 2 つ置く（Mesh は共有し、Material は物ごと）。
    void CreateMarkers();

    /// @brief LoadModel で読んだモデルを描く GameObject を 1 つ作る（Marker と球に使う）。
    /// @param name     GameObject の名前
    /// @param position 置く位置
    /// @param model    LoadModel で読んだモデル（Mesh と Material を MeshRenderer へ移す）
    /// @return 作った GameObject
    Engine::GameObject& CreateModelObject(std::string name, const Engine::Vector3& position, Engine::Model model);

    /// @brief 格子の箱を作る（立方体の Mesh に Assets/Textures/Lattice.png を貼り、切り抜きと両面にして回す）。
    void CreateLatticeCube();

    /// @brief ガラスの箱の組を作る（回る空の親の下に、A が 1 未満の赤と青の箱を 1 つずつ置く）。
    void CreateGlassPair();

    /// @brief ガラスの箱を 1 つ作る（立方体の Mesh に、色だけの Material を付ける）。
    /// @param parent        親（ガラスの箱の組）
    /// @param name          GameObject の名前
    /// @param localPosition 親から見た位置
    /// @param color         基本色（A が 1 未満なら、透明のパスで混ぜて描く）
    void CreateGlassBox(Engine::GameObject& parent, std::string name, const Engine::Vector3& localPosition, const Engine::Vector4& color);

    /// @brief Assets/Models/ToonBall/ToonBall.obj の球を LoadModel で 3 つ置く（Lit の球と、トゥーン、スフィア、輪郭線を入れた 2 つの Toon の球）。
    void CreateToonBalls();

    /// @brief Assets/Models/PmxBall/PmxBall.pmx の球を、Toon のシェーダーで LoadModel して置く（材質の値は .pmx から入る）。
    void CreatePmxBall();

    /// @brief Assets/Models/PmxDoll/PmxDoll.pmx の人形を、Toon のシェーダーで LoadModel して置き、Animator でコードのポーズを付け、
    ///        BoneSwing でほかの骨を揺らす。
    void CreatePmxDoll();

    /// @brief 粒の見本: 加算の火花（上へ噴いて落ちる）と、アルファの煙（大きくなりながら昇る）の ParticleEmitter を、回る親の立方体の上の奥に置く。
    void CreateParticles();

    /// @brief 点光源とスポットの見本: 橙の点光源（PointLight）を手前の 3 つの球の少し上の前に、青白いスポット（SpotLight）を人形の右の
    ///        影の地面の上に置く（どちらも影を落とさず、動かさない）。太陽（Sun）より後に作るので、平行光源は太陽のまま。
    void CreatePunctualLights();

    /// @brief 音の見本を置く: カメラに AudioListener、BgmPlayer に BGM の AudioSource、子の立方体に 3D のうなりの AudioSource
    ///        （うなりを回る子の立方体に付けるのは、カメラの左右を回って聞こえ、3D の音だと分かるようにするため）。
    ///        Space の効果音の音を m_beepSound に読む。
    void CreateAudioDemo(Engine::GameObject& camera, Engine::GameObject& humSource);

    /// @brief 形の見本: MeshPrimitives の球、円柱（Toon と輪郭線）、トーラス（回す）を、人形と右の床の間の地面に並べる。
    void CreateShapeSamples();

    /// @brief 影を受ける地面（平面の Mesh。描くだけで、Collider は付けない）を、手前の球と人形と Marker の下に敷く（投げる立方体の落ちる左は避ける）。
    void CreateShadowGround();

    /// @brief 画面の 2D の UI の見本: 下の帯、その上の真ん中のボタン（UiToggleButton で左上の板と字を出し入れする）、左上の板、右上の回したアイコンの
    ///        UiImage と、題名、ボタンの字、板の字の UiText を置く。
    void CreateUiDemo();

    /// @brief 積み重ねる箱の数。
    static constexpr std::size_t kStackBoxCount = 3;

    DemoMeshes m_meshes;
    std::shared_ptr<Engine::Shader> m_litShader;
    std::shared_ptr<Engine::Shader> m_toonShader;
    Engine::GameObjectHandle m_thrownCube;
    std::array<Engine::GameObjectHandle, kStackBoxCount> m_stackBoxes;
    std::shared_ptr<const Engine::SoundClip> m_beepSound; ///< Space で鳴らす効果音（読めなければ nullptr で、鳴らない）
};
