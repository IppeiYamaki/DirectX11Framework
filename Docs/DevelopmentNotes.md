# DirectX11_Framework

C++20 / DirectX11 で、コードで GameObject と Component を組んでゲームを作るためのフレームワーク。2026-09-26 に作り直しを始めた（旧版のコードは残していない）。

## 状態

作り直しの途中（2026-10-27 の時点）。次のことができる（機能のまとまりの順。使い方は、それぞれの節）。

- Scene と描画: Scene・GameObject・Component で組んだ 3D の物を描いて動かす
- 物理: Rigidbody（重力と速度で動かす）・Collider（球・箱・カプセル）・衝突と Trigger のコールバック・重なりの押し戻し（積み重ね、Kinematic で押す）
- 物理の問い合わせ: Collider の形にレイを当てる（`Engine::TryRaycast`。最も近い 1 つ）か、形を重ねる（`Engine::OverlapSphere` / `OverlapBox` / `OverlapCapsule`）。画面の点（マウス）からのレイは `Engine::Ray::TryFromScreenPoint`。使い方は「物理の問い合わせ」の節
- テクスチャ: Game の `Assets/` の png や jpg を `AssetManager::LoadTexture` で読み、Material に貼って描く。使い方は「資産（Assets）」の節の「テクスチャ」
- モデル（OBJ）: Blender などで書き出した `Assets/` の OBJ を、`.mtl` の色とテクスチャごと `AssetManager::LoadModel` で読み、`usemtl` の材質ごとのサブメッシュを、それぞれの Material で描く（形だけを `AssetManager::LoadMesh` で読み、Game が作った Material を付けてもよい）。使い方は「モデル（OBJ）」と「材質（.mtl）と LoadModel」の節
- モデル（PMX）: MMD の PMX（2.0 と 2.1）を、Toon のシェーダーを渡して `AssetManager::LoadModel` で読み、材質の値（色、両面、テクスチャ、トゥーン、スフィア、輪郭線）を Material に入れる。同じ GameObject の `Engine::Animator` で、骨（FK、回転の付与、IK）でスキンし、モーフ（頂点、材質、グループ）で表情を変え、VMD のモーション（`AssetManager::LoadMotion`）で骨と表情を時間に沿って動かし（負の速さで逆にも再生し、`CrossFadeMotion` で 2 本のモーションを混ぜて切り替える）、剛体とジョイントの表で髪やスカートなどの揺れものを Jolt Physics で揺らす。使い方は「モデル（PMX）」の節（骨と表情は、その中の「骨とスキン」、モーションは「モーション（VMD）」）
- 基本形状: 立方体、球、カプセル、円柱、平面、トーラスの Mesh を、ファイルを読まずにコードで作る（`Engine/Graphics/MeshPrimitives.h`。半径と高さは Collider と同じ意味）。使い方は「基本形状」の節
- 再配布できない素材: `Assets/Private/` に置く（コミットしない）。「資産（Assets）」の節の「再配布できない素材」の項目
- Material の描き方: 両面（`Material::SetDoubleSided`）、切り抜き（`Engine::AlphaMode::Cutout`）、半透明（基本色の A を 1 より小さくするか `Engine::AlphaMode::Blend`。不透明の物を描いた後に、物ごとにカメラから遠い順で、後ろの色と混ぜて描く）。`LoadModel` は、テクスチャに透ける画素のある材質を `Engine::AlphaMode::Blend` にする。使い方は「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」
- トゥーン、スフィア、輪郭線: 標準の Toon のシェーダー（`Engine::StandardShader::Toon`）で、MMD の見た目の陰（`Material::SetToonTexture`）とスフィア（`Material::SetSphereTexture`、`Material::SetSphereMode`）を付ける。`Material::SetOutlineEnabled` の Material には、どのシェーダーでも輪郭線を描く。`Material::SetOutlineAveragedNormalsEnabled` で、輪郭線を同じ位置の頂点の法線を平均した向きに押し出し、箱の角や円柱の蓋の縁でも殻が割れないようにする（既定 on。off にすると頂点の法線で押し、MMD と同じになる）。`.mtl` からは読まず、Game のコードで入れる（PMX は材質の値から入る）。使い方は「Material の描き方（両面、切り抜き、半透明）」の節
- 発光: Material ごとの発光の強さとマスク（`Material::SetEmissionStrength`、`Material::SetEmissionMask`）。Lit と Toon で、光と影の後の色に材質の色を足し、カメラのブルームでにじむ（既定は強さ 0 で光らない）。使い方は「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「発光」
- 反射とリム: Material ごとの段の付いた反射（スペキュラ。`Material::SetSpecularEnabled`）と N·V のリム（`Material::SetRimEnabled`）。Lit と Toon で、光と影の後の色に、Blinn-Phong の反射を硬い段となだらかな段で切った光と、視線と平行に近い縁の光を足す（既定はどちらも off。PMX は反射色と反射の強さが入る）。使い方は「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「反射」と「リム」
- 描く先: `Engine::RenderTarget`（裏のバッファの代わりに描く色と深度の的）。影の絵と、ポストエフェクトの場面の的・ブルームの段・FXAA の中間の的に使う
- 光: `Engine::LightComponent` の種類（`Engine::LightType`）で、平行光源 1 つと、点光源とスポット（影なし）を場面の全体で 16 個まで置く。点光源とスポットは、Lit はランバート、Toon はトゥーンのランプで、光ごとに拡散と段の付いた反射を足す。使い方は「光」の節
- 影: 平行光源の影を、カメラから「影の距離」までを段（カスケード）に分けたシャドウマップで付ける。使い方は「影」の節
- ポストエフェクト: カメラ（`Engine::CameraComponent`）ごとのブルームと、出口の色（肩のトーンマップと露出、ディザ）と、縁のぎざぎざを和らげる FXAA。使い方は「ポストエフェクト」の節
- 空: カメラと同じ GameObject に `Engine::SkyComponent` を付けると、背景が、光の向きにそろった太陽のある手続きの空（大気の散乱の簡易形。地平線の下は地面の色）になる。使い方は「空」の節
- 粒: `Engine::ParticleEmitter` で出して CPU で動かし、カメラを向く板にして、加算かアルファで描く。使い方は「パーティクル」の節
- 2D / UI: GameObject に `Engine::UiImage` を付けると、画面に重ねる 2D の四角（テクスチャ × 色）を、アンカーと基準の解像度（`Scene::SetUiCanvasSettings`）で置き、ポストエフェクトの後に描く（`Engine::SpritePass`。光らず、ディザと FXAA も掛からない）。マウスが四角の中かは `UiImage::IsScreenPointInside` で見る。使い方は「2D / UI（画面の画像）」の節
- 文字: GameObject に `Engine::UiText` を付けると、画面に重ねる字（日本語を含む）を、UiImage と同じ置き方の四角の中に、行送り、揃え、折り返し、簡単な禁則で並べ、縁取りを付けて描く。字体は Windows のシステムのフォント（`AssetManager::LoadFont`。DirectWrite）で、使う字だけを SDF にしてアトラスに入れる。使い方は「文字」の節
- カメラの操作: Engine の標準の Component `Engine::SceneViewCameraController` を付けたカメラを、Unity の SceneView のように、マウスとキーボードで動かす（Release でも動く。Debug 構成では、インスペクターで選んだ物へ、F か階層のダブルクリックで寄る）。使い方は「カメラの操作」の節
- 入力: キーとマウスと、XInput のパッド 4 台（ボタン、スティック、トリガー）を、同じ `Engine::Input` で読む。パッドの使い方は「パッド」の節
- 音: Windows の XAudio2 で WAV を鳴らす。GameObject に `Engine::AudioSource` を付けて鳴らし、`Engine::AudioListener` で 3D の音にする。使い方は「サウンド」の節
- コルーチン: Component のメンバ関数を `Engine::Coroutine` を返す関数にし、`co_await` で秒（時間の倍率あり・なし）、フレームの数、条件、子のコルーチンを待つ（`StartCoroutine` で始め、続きは毎フレームの Update の後に動く）。使い方は「コルーチン」の節
- Tween: 値を時間で動かす（`Engine::Tween` は曲線を通した 0〜1 の値を、`Engine::TweenValue` は float・Vector2〜4・Quaternion を補間した値を apply に渡す。コルーチンの関数なので、`co_await` で終わるまで待つか、`StartCoroutine` で並べて動かす。曲線は Penner のイージングの `Engine::Ease`。前の物を止めて始め直す `RestartCoroutine`）。使い方は「Tween」の節
- 描画の確かめの道具: 描画のパスを、パスの名前の GPU のマーカーで囲む（RenderDoc の Event Browser に名前が並ぶ）。`Application::RequestScreenshot` で、全部のパスを描いた後の画面を PNG に撮る（DemoScene では F9）。どちらも Release でも働く。使い方は「描画の確かめの道具」の節
- デバッグ表示（Debug 構成）
  - 線: Collider の形などを線で描く（`DebugDraw`）
  - ImGui の土台: Dear ImGui の窓を出し、画面の端にくっつけて並べられる。ImGui の入力欄を使っている間はゲームにキーを渡さない。ImGui の窓の上で押したマウスと、窓の上で回したホイールもゲームに渡さない。Game からは `IGame::OnDebugGui` で窓を出す
  - 言語: デバッグ表示の日本語と英語を切り替える（文字はメイリオで出す）。起動時の言語は `Source/Main.cpp` の `m_debugLanguage` の 1 行で決め、実行中は Debug の窓の一番下の「言語 / Language」で切り替える
  - シーンの窓: 左に「階層」、右に「インスペクター」の窓を出す。選んだ GameObject の有効、Transform の位置・回転・大きさ、Component の有効と値（Rigidbody の質量、Collider の大きさ、ライトの色など。Component ごとに開閉できる見出しの中に出し、開閉は型（同じ型が複数あれば何番目か）ごとに覚える。ライトの向きは Transform の回転で直す）をその場で変えられる。選んだ物は、画面の取っ手を左ドラッグして、動かし、回し、大きさを変えられる（移動と回転はワールドかローカルの軸、大きさはローカルの軸。インスペクターの 1 行か W / E / R で切り替える。「ギズモ（Debug）」の節）。値は保存しない。Debug の窓の「シーンの窓」で出す・消す
  - コードとしてコピー: Transform と Component の値を、ソースに貼れる形にしてクリップボードに入れる。使い方は「コードとしてコピー」の節
  - シェーダーの読み直し: 標準のシェーダーの .hlsl を直して F5（か「デバッグ」の窓のボタン）を押すと、アプリを止めずに新しいシェーダーで描く。全部をコンパイルでき、C++ と食い違わないときだけ入れ替える。使い方は「シェーダーの読み直し（Debug）」の節
  - 資産の窓: `AssetManager` が読んだテクスチャ、Mesh、モーション、音を、持ち主の数とファイルから読んだ回数と一緒に並べる。テクスチャの縮小と、リポジトリの `Assets` からの読み直し、音の試しもできる。「デバッグ」の窓の「資産の窓」で出す。使い方は「資産の窓（Debug）」の節
- 残り（Game のシェーダーの読み込みなどのアセットの管理の続きなど）は、GameDevHub の `Projects/DirectX11_Framework/architecture.md` のとおりに作る

## 動作確認の DemoScene

動作確認の DemoScene のコードは `Source/Game/Scenes/DemoScene.cpp` にある。置いてある物の説明は、`Source/Game/Scenes/DemoScene.h` のクラスの注釈（見本ごとの段落）と、各節の「動作確認の DemoScene」の行にある。

| 入力 | 構成 | 振る舞い | 持ち主 |
|---|---|---|---|
| Space | Debug と Release | 短い効果音を鳴らす（「サウンド」の節） | DemoScene |
| F1 | Debug | デバッグの線を出す・消す | DemoScene |
| 左クリック（下の真ん中の UI のボタン） | Debug と Release | 左上の UI の板と字を出す・消す（押している間だけボタンが明るい。Alt + 左はカメラの回り込みで、ボタンは反応しない。「2D / UI（画面の画像）」の節） | ボタンの `UiToggleButton` |
| C | Debug と Release | 奥の左のマーカーが、跳ねて 1 回転し、弾んで下りる（「コルーチン」と「Tween」の節の見本。時間の倍率は、Debug 構成の「デバッグ」の窓の「時間」の見出しで変える） | マーカーの `HopSequence` |
| Esc | Debug と Release | 終わる | GameMain |
| ← → | Debug と Release | 撮影用の Scene へ切り替える（→ で 1 番の Scene へ、← で 12 番の Scene へ。「撮影用の Scene」の節） | GameMain の `ShowcaseSwitcher` |
| F9 | Debug と Release | 画面を PNG に撮る（実行ファイルの隣の `Screenshots/`。「描画の確かめの道具」の節） | GameMain |
| F5 | Debug | 標準のシェーダーを、元の .hlsl から読み直す（「シェーダーの読み直し（Debug）」の節） | GameMain |
| マウスと、右ボタン + キー | Debug と Release | カメラを動かす（「カメラの操作」の節の表のとおり） | MainCamera の `Engine::SceneViewCameraController` |
| F、階層のダブルクリック | Debug | インスペクターで選んだ物へ寄る（「カメラの操作」の節の「選んだ物へ寄る」） | `SceneDebugPanel` |
| 左ドラッグ（ギズモの取っ手） | Debug | インスペクターで選んだ物を動かす・回す・大きさを変える（「ギズモ（Debug）」の節） | `SceneDebugPanel` の `Engine::TransformGizmo` |
| W / E / R（右ボタンを押していない間） | Debug | ギズモを移動・回転・大きさに切り替える（「ギズモ（Debug）」の節） | `SceneDebugPanel` |
| X（右ボタンを押していない間） | Debug | ギズモの移動と回転の軸を、ワールドとローカルで切り替える（「ギズモ（Debug）」の節） | `SceneDebugPanel` |
| パッド | ― | 操作には使わない。「デバッグ」の窓（Debug 構成）の「パッド」の見出しに状態が出る（「パッド」の節） | ― |

## 撮影用の Scene

ポートフォリオの作品ページの写真を撮るための Scene（撮影用の Scene）。技術の項目ごとに 1 つずつ、12 の Scene があり、DemoScene と輪になって並ぶ。コードは `Source/Game/Scenes/Showcase/`（土台は `ShowcaseScene`、切り替えは GameMain が持つ `ShowcaseSwitcher`）。起動したときの場面は DemoScene のまま。

- 切り替え: ← → で前・次の Scene（DemoScene → 1 → 2 → … → 12 → DemoScene。Debug と Release）。Debug 構成では、「デバッグ」の窓の「撮影の Scene」の見出しの一覧からも選べる。撮影用の Scene の形（立方体などの Mesh）は、最初に移るときに 1 回作り、終わるまで持つ
- 札: Scene に入ると、画面の下の真ん中に、番号、Scene の名前、使えるキーを 4 秒出して、薄れて消える。数字のキーで切り替えたときも、切り替えた後の状態を 2.5 秒出す。札が消えてから F9 で撮る
- 比べのキー: 数字のキー 1〜4 で、その Scene の見せ方を切り替える（on と off を同じカメラで撮り比べる。下の表）。テンキーの数字は使わない。F1 でデバッグの線を出す・消す（Debug 構成。DemoScene と同じ）
- カメラ: どの Scene の MainCamera にも `Engine::SceneViewCameraController` を付けてある（「カメラの操作」の節の操作。Release でも動く）。起動したときの視点は、下の表の「写す物」が全部入る向き
- 構成: ImGui の窓を写さない絵は Release で撮る。インスペクターを使う絵（影の段の色分け）、デバッグの線、デバッグの窓の絵は Debug で撮る。Debug 構成では、左右にドッキングしたシーンの窓の間に Scene が狭く出る（画面の UI は窓の全体に対して置かれ、左右の端が窓に隠れる）。「デバッグ」の窓の「シーンの窓」を外すと、Scene が窓の全体に出る（インスペクターで変えた値は、外しても残る）

| 番号 | Scene | 写す物 | 数字のキー |
|---|---|---|---|
| 1 | 影（カスケードシャドウマップ） | 奥へ 60 m 続く柱の回廊と、手前の球・トーラス・箱の影。段の色分けは、Debug 構成のインスペクターで Sun の LightComponent の「影の段を色で見る」を on にする | 1 太陽の高さ（50° ⇄ 22°）、2 影の距離（60 m ⇄ 20 m） |
| 2 | 光と陰影 | 夜の広場の、色の違う点光源 6 つとスポット 3 つ、反射とリムを付けた 3 つの球（Lit、Toon、暗い Lit）、発光する箱と輪 | 1 点光源とスポット、2 反射とリム、3 発光 |
| 3 | トゥーン・スフィア・輪郭線 | 前の列の Lit、Toon、加算のスフィア、乗算のスフィア（と反射とリム）の球。後ろの列の、輪郭線を頂点の法線で押し出した円柱と立方体（左。角で割れる）と、平均した法線で押し出した物（右。つながる） | 1 輪郭線、2 後ろの列を回す、3 スフィア |
| 4 | 半透明と切り抜き | 回る台の上の 4 色のガラスの箱（遠い順に混ぜて描く）。格子の衝立・箱・球（切り抜きと両面。穴の形の影） | 1 回す、2 切り抜き ⇄ 不透明、3 両面 |
| 5 | ポストエフェクト | 暗い部屋の、白く飛ぶ床の光の輪（スポット）、奥の光る輪、光る球、明るい床の前の細い棒（全部 on で始まる） | 1 ブルーム、2 トーンマップ、3 FXAA、4 ディザ |
| 6 | 手続きの空 | 平原の立石の弧と球と輪、地平線と空（昼は太陽がカメラの後ろ、夕方と朝は太陽がカメラの前の空に入り、立石が影絵になる） | 1 昼、2 夕方、3 朝、4 一日を流す（40 秒） |
| 7 | パーティクル | 夜の焚き火。炎の芯・炎・火花（加算）、煙（アルファ）、揺れる炎の光 | 1 炎と火花、2 煙、3 光のゆらぎ |
| 8 | 画面の UI と文字 | 野原の上に重ねた、縁取りの題名、状態の板とゲージ、アイコン、マウスで明るくなるボタン、会話の窓（折り返しと禁則） | 1 会話の文を次へ、2 縁取り、3 UI を出す・消す |
| 9 | MMD のキャラクター（全身とモーション） | 丸い舞台の真ん中の、起動の引数で渡した PMX のモデル（引数が無いか、読めなければ、舞台だけを出し、札で引数を案内する）。立ち姿、足の IK、VMD のモーション（自作の踊りと、引数のモーション） | 1 立ち姿 ⇄ 足の IK（右足を台に乗せ、体が斜めを向く）、2 モーション、3 モーションを止める・動かす（動きの途中を撮る） |
| 10 | MMD のキャラクター（表情と揺れもの） | 撮影の背景の前の、VRoid のサンプルを PMX にしたモデル（`Assets/Models/BetaAvatarSample1/`）の胸から上。表情のモーフ（笑顔、怒り、悲しみ、びっくり、ウィンクなど 9 つ）と、首を振ったときの髪の揺れもの（脚は動かさない。脚を大きく動かすと、スカートを脚が突き抜けて見えるため） | 1 表情、2 首を振る・止める、3 揺れものの物理の on/off（首を振りながら off にすると、髪が頭に固く付いて動く） |
| 11 | 物理（積み重ねと当たり） | 囲いの中の箱のピラミッドと、斜面から落ち続ける球・箱・カプセル（Debug 構成では Collider の線） | 1 落とし直す、2 落とすのを止める・始める |
| 12 | 基本形状 | 立方体、球、カプセル、円柱、平面、トーラスを、市松の Lit（後ろの段の上）と Toon と輪郭線（前）の 2 列で | 1 回す、2 市松 ⇄ 単色、3 輪郭線 |

- モデルとモーション（9 番の Scene）: 撮るモデルは、Scene のコードに書かず、起動の引数で渡す（コミットしない素材（`Assets/Private/` の中）を、コードと文書にパスを書かずに撮るため。FW-AST-001）。`--showcase-model=<Assets からのパス>`（.pmx。1 つ）と `--showcase-motion=<Assets からのパス>`（.vmd。何回でも書け、数字のキー 2 で順に選ぶ）。Visual Studio では、プロジェクトのプロパティの「デバッグ」の「コマンド引数」に書く（`.vcxproj.user` に入り、コミットされない）。骨は MMD の標準の名前（左腕、右腕、右足ＩＫ など）で探し、立ち姿は、T ポーズの休みの姿勢から両腕を下ろす
- 自作の踊り（9 番の Scene の数字のキー 2 の最初のモーション）: `Assets/Motions/ShowcaseDance.vmd`。標準の名前の骨を持ち、休みの姿勢が T ポーズの PMX に当たる。表示/IK の節で足ＩＫ を on にするので、センターが沈むと足は床に付いたまま、ひざが曲がる。引数のモーション（足ＩＫ のキーの無い FK のモーション）は、足の IK を切って再生する（`CharacterPoser`）。大きく歩き回るモーションは画面から出るので、ホイールで引くか、センターの水平の移動を 0 にした写しを作って渡す。10 番の Scene で顔だけを撮るときは、ホイールで寄る

## 資産（Assets）

Game が読むファイル（テクスチャ、モデル、音。資産）の置き方と読み方。Engine が使う標準のシェーダーは `EngineAssets/` にあり、AssetManager を通さない。

- 置き場所: リポジトリのルートの `Assets/` の下（例: `Assets/Textures/Checker.png`、`Assets/Models/Marker/Marker.obj`）。ビルドのときに、実行ファイルの隣の `Assets/` に写り、AssetManager はそちらを読む（写り方と、消したファイルが出力に残ることは「ビルドの設定」の節）
- 読み方: Scene と Component からは `GetServices().GetAssetManager()`、GameMain からは `GetAssetManager()`（`Engine::Application`）で AssetManager を取り、テクスチャは `LoadTexture`、モデルは `LoadModel`（形と、`.mtl` から作った Material の束）か `LoadMesh`（形だけ）で読む（`Engine/Graphics/Resources/AssetManager.h` を include する）。Scene の `OnLoad` で読む。`LoadModel` の束は、`MeshRenderer::SetMesh` と `SetMaterials` に `std::move` で渡す。`LoadMesh` の Mesh は `MeshRenderer::SetMesh` で付け、Game が作った Material を `SetMaterial` で付ける（テクスチャは `Material::SetBaseColorTexture` で Material に貼る）。テクスチャの色に Material の基本色を掛けて描く（基本色を白にすると、絵のままの色になる）

```cpp
// Scene の OnLoad の中（m_litShader は、DemoScene と同じく GameMain から受け取る Lit のシェーダー）
Engine::AssetManager& assets = GetServices().GetAssetManager();

// .mtl の色とテクスチャごと読む。読めなければ Error を出し、m_mesh は nullptr（何も描かない）
Engine::Model model = assets.LoadModel("Models/Marker/Marker.obj", m_litShader);
if (Engine::Material* nose = model.FindMaterial("Nose")) { // .obj の usemtl の名前で探す
    nose->SetBaseColor(Engine::Vector4(0.2f, 0.45f, 1.0f, 1.0f)); // LoadModel は呼ぶたびに Material を作るので、この物だけが変わる
}
Engine::GameObject& marker = CreateObject("Marker");
Engine::MeshRenderer& renderer = marker.AddComponent<Engine::MeshRenderer>();
renderer.SetMesh(std::move(model.m_mesh));
renderer.SetMaterials(std::move(model.m_materials)); // サブメッシュごとに 1 つ（同じ順）

// 形だけを読み、Game が作った Material を 1 つ付ける（.mtl は読まない）
auto material = std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
material->SetBaseColorTexture(assets.LoadTexture("Textures/Checker.png")); // 読めなければ nullptr。そのときは基本色だけで描く
Engine::GameObject& plainMarker = CreateObject("PlainMarker");
Engine::MeshRenderer& plainRenderer = plainMarker.AddComponent<Engine::MeshRenderer>();
plainRenderer.SetMesh(assets.LoadMesh("Models/Marker/Marker.obj")); // 読めなければ nullptr。そのときは何も描かない
plainRenderer.SetMaterial(std::move(material)); // Material を 1 つ付けると、モデル全体がその色とテクスチャになる
```

- パスの書き方: `Assets` からの相対パスで書く（`LoadTexture`、`LoadMesh`、`LoadModel` で同じ）。先頭に `Assets/` を付けない（付けると「ファイルが無い」の Error に、外すように書き添える）。区切りは `/` でも `\` でもよい。英字の大文字小文字は区別しない（`textures/checker.png` も同じファイル）。`..` で `Assets` の外に出るパスと、`C:/...` や `/...` のようなルートの付いたパスは、Error を出して読まない
- コミットする資産のファイル名とフォルダ名は ASCII にする。日本語にするときは、`u8"テクスチャ/赤.png"` か `L"テクスチャ/赤.png"` のように書く（ふつうの `"..."` では、止まるか、別の文字に化けて「ファイルが無い」になる）。`Assets/Private/` の中のファイル名は、元の名前のままでよい（「再配布できない素材」の項目）。`.mtl` に書いたテクスチャの名前は、`.mtl` を UTF-8 で書けば、日本語などでもよい（「材質（.mtl）と LoadModel」の節）
- 同じファイルを何回読んでも、使われている間は同じ Texture か Mesh が返る（ファイルを読み直さない。`LoadMesh` と `LoadModel` も、同じ `.obj` か `.pmx` なら同じ Mesh を返す）。誰も使わなくなったら、そのとき解放される。`LoadModel` の Material は、呼ぶたびに新しく作る（`.mtl` も呼ぶたびに読む。PMX の材質の値は、Mesh と一緒に覚えたものを使う）
- Scene を切り替えると、前の Scene だけが使っていたテクスチャと Mesh は解放され、新しい Scene でまた読む。読み直したくないものは、GameMain が `GetAssetManager().LoadTexture(...)` か `GetAssetManager().LoadMesh(...)` で読んで `shared_ptr` を持っておき、`OnFinalize` で手放す（終わるときに手放していないテクスチャか Mesh があると、AssetManager が Warn を出す）
- 読めなかったとき: Error のログを出して nullptr を返す（`LoadModel` は、`m_mesh` が nullptr で `m_materials` が空の `Model` を返す）。止まらない（何が読めないかは「テクスチャ」、「モデル（OBJ）」、「材質（.mtl）と LoadModel」、「モデル（PMX）」の節）。ログは Visual Studio の出力の窓に出る（デバッガーを付けずに起動すると見えない）ので、Debug 構成では、インスペクターの MeshRenderer に、Mesh の頂点と三角形の数（「Mesh: 頂点 42、三角形 20」か「(Mesh なし)」。サブメッシュが 2 つ以上なら「、サブメッシュ 3」が付く）と、テクスチャの大きさ（「テクスチャ: 256 x 256」か「テクスチャ: なし」。透ける画素（アルファが 255 でない画素）のあるテクスチャには「（透ける画素あり）」が付く）を出す。Material が 2 つ以上なら、「表示する Material」の欄で番号を選ぶと、その番号のサブメッシュの三角形の数、色、テクスチャを出す。読めなかったことは覚えないので、呼ぶたびに Error が出る
- 出どころの表: コミットする資産を足したら、同じコミットで `Assets/README.md` の表に、ファイル、作り方か入手元、ライセンスを書く（FW-AST-001）。コミットしてよいのは、自作のものと、規約が再配布を許すものだけ
- 音: WAV を `AssetManager::LoadSound` で読む。置き場所とパスの書き方は、テクスチャとモデルと同じ（読める形と鳴らし方は「サウンド」の節）
- 字体: `AssetManager::LoadFont(L"Yu Gothic UI")` で、Windows のシステムのフォントの字体を開き、字のアトラス（`Engine::Font`）にする（`Assets/` のファイルは読まない。同じファミリーと太さは、使われている間は同じ Font。「文字」の節）
- 再配布できない素材: 規約が再配布を許さない素材（MMD のモデルなど）と、許すかが分からない素材は、`Assets/Private/<名前>/` に、元の規約の文書と一緒に置く。`.gitignore` で git の対象から外れる（追跡するのは `Assets/Private/README.md` だけ）。ほかの資産と同じく `Assets` からの相対パスで読めるが、その中を指すパスはコミットするコードと文書に書かない（試す行は、コミットする前に消す。FW-AST-001）。ビルドの出力にも写るので、出力を人に渡すときは消す（置き方と注意は `Assets/Private/README.md`）

### テクスチャ

- 動作確認の DemoScene: 回る親の立方体と積む箱に、市松模様の `Assets/Textures/Checker.png` を貼る
- 読めなかったとき（パスの誤り、ファイルが無い、画像でない、大きすぎる）: nullptr のまま `SetBaseColorTexture` に渡してよく、そのときは基本色だけで描く（テクスチャの無い Material と同じ色）
- 読める形式: Windows の WIC が読めるもの（PNG、JPEG、BMP、GIF の 1 枚目、TIFF、WebP など。拡張子ではなく中身で見分ける）。DDS、TGA、EXR、HDR は読めるとは考えない（使わない）。色はいつも 8 ビットの RGBA にし（16 ビットの PNG も 8 ビットになる）、ミップを作る。1 辺が 16384 を超える画像は読めない。色はガンマのまま扱い、PNG の色の情報（sRGB、gAMA、iCCP）は使わない
- 透ける画素: テクスチャを作るとき（`Texture::Create`）に、アルファが 255 でない画素があるかを 1 回だけ調べて覚える（`Texture::HasTransparentPixels`。`LoadModel` が材質のアルファの使い方を選ぶのに使う。「材質（.mtl）と LoadModel」の節の「テクスチャのアルファ」）。Game が画素から作るテクスチャも同じ。見つけたら止めるので、全部が不透明の画像がいちばん時間がかかる（4096 × 4096 で Release 7 ms ほど、Debug 13 ms ほど。2026-10 に開発の PC で測った値）
- 簡易にしているところ: 読むのはメインのスレッドだけで、裏での読み込みと、ファイルを変えたときの読み直し（ホットリロード）は無い。Material に貼れるテクスチャは、基本色、トゥーン、スフィアの 3 枚（トゥーンとスフィアは Toon のシェーダーだけが使う。「Material の描き方（両面、切り抜き、半透明）」の節の「標準のシェーダー」）で、サンプラーは 2 種類（線形で繰り返す s0 と、線形で端を伸ばす s1）。テクスチャのアルファは、Material を切り抜き（`Engine::AlphaMode::Cutout`）にしたときの画素の捨て方と、混ぜて描くとき（`Engine::AlphaMode::Blend` か、基本色の A が 1 未満）の透明度と、発光のマスク（`Engine::EmissionMask::BaseColorAlpha`。アルファの使い方によらず読む）に使う（「Material の描き方（両面、切り抜き、半透明）」の節の「切り抜き」「半透明」「発光」）。JPEG の向きの情報（EXIF）は見ない。ミップはガンマのまま平均するので、少し暗くなる。大文字小文字を区別しないのは英字の A〜Z だけ（全角の英字は区別する）

### モデル（OBJ）

- 動作確認の DemoScene: 自作の `Assets/Models/Marker/Marker.obj` を 2 つ `LoadModel` で置く（体は市松模様、鼻は橙、台は灰）。1 つは前を、読み込んだときのカメラの位置へ向け、1 つは鼻だけを青にして回す
- 読めるのは、OBJ のファイルの形（位置、法線、UV）と、`.mtl` の材質（`LoadModel` だけ。「材質（.mtl）と LoadModel」の節）。`LoadMesh` と `LoadModel` は拡張子が `.obj` と `.pmx` のファイルだけを読み（英字の大文字小文字は区別しない。`.pmx` は「モデル（PMX）」の節）、ほかの拡張子（`.fbx` など）は Error を出して読まない
- `LoadMesh` は材質（`.mtl`）を読まない（`.mtl` が無くても何も言わない）。Mesh は `usemtl` の材質の名前ごとのサブメッシュに分かれるが、Game が作った Material を 1 つ付ければ、モデル全体がその Material の色とテクスチャになる。`.mtl` の色とテクスチャを使うなら `LoadModel` で読む
- 置き方: モデルごとにフォルダを作り、`Assets/Models/<名前>/` に、`.obj`、`.mtl`、そのモデルだけが使うテクスチャをまとめる（例: `Assets/Models/Marker/`）。`LoadModel` は、`.mtl` が指すテクスチャを読んで Material に貼る（`LoadMesh` で読むときは、テクスチャを `LoadTexture("Models/<名前>/<ファイル名>")` で読み、Material に貼る）
- Blender の書き出しの設定（File > Export > Wavefront (.obj)）: Path Mode のほかは既定のままでよい（Forward Axis が -Z、Up Axis が Y、Scale が 1、UV Coordinates と Normals に印。Materials の Export に印）
  - Blender では、モデルの前を -Y に向けて作る（Front の視点（テンキーの 1）で正面が見える形）。+Y を前にして作ると、モデルの前が `Transform::Forward()` の逆になり、`LookAt` で背中を向ける
  - 凹んだ面（4 角形以上で、内側にへこんだ角のある面）があるときは、Triangulated Mesh に印を付けて、三角形に分けて書き出す
  - テクスチャを貼ったモデルは、テクスチャをモデルのフォルダ（`Assets` の中）に置き、Path Mode を Relative にして書き出す（既定の Auto は、書き出し先のフォルダの外のテクスチャを、ルートの付いたパスで `.mtl` に書く。ルートの付いたパスは `LoadModel` が読めない）
  - 透かさないテクスチャの画像は、島の外（UV の無い所）もアルファを 255 にして保存する（アルファの要らない画像は RGB で保存する）。アルファが 255 でない画素が 1 つでもあると、`LoadModel` はその材質を混ぜて描き（`Engine::AlphaMode::Blend`）、深度を書かないので、物の中の前後が崩れることがある（「材質（.mtl）と LoadModel」の節の「テクスチャのアルファ」）
- 座標の変換: OBJ（Blender の書き出し）は右手系、このフレームワークは左手系（Y が上、前が +Z）。`LoadMesh` と `LoadModel` は読むときに、位置と法線の X の符号を変え、三角形の順を逆にし、UV の V を `1 - v` にする（OBJ の UV は左下が原点、D3D は左上が原点）。そのため、モデルの前（OBJ の +Z。Blender で -Y に向けた側）は `Transform::Forward()` と同じ向きになり、`GetTransform().LookAt(target)` でモデルの前が target を向く。大きさは変えない（1 を 1 メートルとみなす。大きさは Transform で変える）
- 読める OBJ の範囲
  - `v`（4 つ目から後の値（`w`、頂点の色）は使わない）、`vt`（v の値が無ければ 0）、`vn`（長さを 1 に直す）、`f`（`v`、`v/vt`、`v//vn`、`v/vt/vn` の 4 つの形。角が 3 つ以上の面。番号は正の番号と、負の番号（`-1` はすぐ上の頂点））
  - 行のどこにあってもよい `#` の注釈、空行、先頭の UTF-8 の BOM、LF と CRLF、空白とタブ、数の先頭の `+`
  - `usemtl`（その後の面の材質の名前。名前ごとのサブメッシュにする）、`mtllib`（`LoadModel` が読む `.mtl` の名前）
  - `o`、`g`、`s`、`l`、`p`、曲面の語（`cstype` など）、知らない語は、ログを出さずに読み飛ばす
  - `vt` の無い角の UV は (0, 0) にする。`vn` の無い面は、面の向きから平らな法線を作る
  - 4 角形以上の面は、最初の角から扇形に三角形に分ける
  - 角の番号の組（`v`、`vt`、`vn`）が同じなら、1 つの頂点にまとめる（`vn` の無い面は、平らな法線を持つので、面ごとに別の頂点にする）。サブメッシュをまたいでも、同じ頂点を使う
- サブメッシュ: `usemtl` の名前ごとに 1 つにまとめ、名前が最初に出た順に並べる（同じ名前が何度出ても 1 つ。面の無い名前は入れない）。最初の `usemtl` より前の面と、名前の無い `usemtl` の後の面は、名前の空の 1 つにまとめる（ほかの名前と同じく、最初に出た所に並べる）。名前は書いたまま（UTF-8 のバイトのまま）比べる
- 読めなかったとき（パスの誤り、`.obj` と `.pmx` でない、ファイルが無い、ファイルを読めない、形の誤り、Mesh を作れない）: 形の誤り（番号が 0 か範囲の外、数でない値（`3x`、`1,5`）、`nan`・`inf`・大きすぎる数（`1e40`。0 に近すぎる `1e-50` などは 0 として読む）、数の足りない `v`・`vt`・`vn`、角の書き方の誤り（`1/`、`1//`、`/2` など）、1 つの面の中で形が混ざっている、角が 2 つ以下の面、長さ 0 の `vn`、行の継続（行末の `\`）、面が 1 つも無い）があれば、ファイル全体を読まず、パスと行の番号（面が 1 つも無いときは行の番号なし）と理由を Error に書く。nullptr のまま `SetMesh` に渡してよく、そのときは何も描かない
- 凹んだ面: 扇形に分けると裏返る三角形ができる面があると、ファイルごとに Warn を 1 回出す（その面の数と、最初の面の行の番号）。読むのは止めず、崩れたまま描く。Blender で Triangulated Mesh に印を付けて書き出し直す
- 簡易にしているところ: 読めるモデルは OBJ と PMX だけ（FBX と glTF は読めない。PMX は骨でスキンでき、VMD のモーションの骨とモーフのキーで動かせる。PMX と VMD の範囲は「モデル（PMX）」の節）。1 つの `.obj` の中の物体（`o`、`g`）は、全部 1 つの Mesh にまとまる（分かれるのは材質ごとのサブメッシュだけ。物体ごとに動かすなら、別の `.obj` に書き出す）。凹んだ面は崩れることがある。行の継続、曲面、線、点は読まない。面に 1 つでも誤りがあれば、ファイル全体を読まない。法線の無い面は平らに見える（スムーズのグループは使わない）。インデックスは 32 ビットだけ。Mesh はローカルの境界の箱（休みの姿勢の頂点の最小と最大）を持つ（選んだ物へ寄るときにだけ使う。「カメラの操作」の節）。読むのはメインのスレッドだけで、Debug 構成では遅い（四角形 10 万枚・15 MB の OBJ の解析に 1.3 秒ほど。Release では 0.2 秒ほど。2026-10 に開発の PC で測った値）

### 材質（.mtl）と LoadModel

- `LoadModel(path, shader)` は、形（Mesh）と、サブメッシュごとの Material の束 `Engine::Model`（`Engine/Graphics/Model.h`）を返す。`m_materials` はサブメッシュと同じ数と順で、`.mtl` の材質から、引数のシェーダー（`Engine::StandardShader::Lit` か `Engine::StandardShader::Toon`。「Material の描き方（両面、切り抜き、半透明）」の節の「標準のシェーダー」。DemoScene は GameMain から受け取る Lit と Toon を渡す。nullptr はアサートで止まる）で作る
- Mesh とテクスチャは共有し（2 回目からは `.obj` と `.pmx` を読まない）、Material は呼ぶたびに新しく作る。そのため、1 つの物の色を変えても、ほかの物は変わらない。同じ `Model` の Material を 2 つの MeshRenderer に渡すと共有になるので、分けたいなら `LoadModel` をもう一度呼ぶ
- MeshRenderer には `std::move` で渡す（`Model` を持ち続けると、Material の持ち主が 2 になり、インスペクターに「Material の持ち主」が出る）
- `FindMaterial(name)`: `.obj` の `usemtl` の名前か、PMX の材質の日本語の名前（UTF-8。`/utf-8` でビルドしているので、`FindMaterial("顔")` と書ける）でサブメッシュを探し、その番号の Material を返す（無ければ nullptr。同じ名前が 2 つ以上なら最初のもの）。返すのは所有しないポインタなので、持ち続けるなら `m_materials[i]` の `shared_ptr` を写す
- `.mtl` で読むもの: `newmtl`、`Kd`（基本色の RGB）、`d`（基本色のアルファ。1 が不透明）、`Tr`（`d` の無い材質だけ、アルファを `1 - Tr` にする。`d` があれば、書いた順によらず `d` を使う）、`map_Kd`（基本色のテクスチャ）。ほかの語（`Ns`、`Ka`、`Ks`、`Ke`、`Ni`、`illum`、`map_Bump`、`map_d` など）と知らない語は、ログを出さずに読み飛ばす。キーは書いたまま比べる（`map_kd` は知らない語になる）
- トゥーン、スフィア、輪郭線: `.mtl` に語が無いので読まない（MTL の球の反射マップ `refl -type sphere` も、足すか掛けるかを書けないので読まない）。Toon のシェーダーで読んだモデルの Material を `FindMaterial` で探し、Game のコードで `SetToonTexture`、`SetSphereTexture`、`SetSphereMode`、`SetOutlineEnabled`、`SetOutlineColor`、`SetOutlineSize` を呼ぶ（「Material の描き方（両面、切り抜き、半透明）」の節の例。PMX は材質の値から入る。「モデル（PMX）」の節）
- `Kd` の色: Blender と同じく線形の値として読み、sRGB の式でガンマの値に直す（このフレームワークは色をガンマのまま計算する）。Blender の色の窓で 16 進の値を `808080`（128 の灰色）にすると、`.mtl` には `Kd 0.215861` と書かれ、読むと 128 に戻る。手で `.mtl` を書くときも、線形の値で書く（`Kd 0.5` は 188 になる）。数は 1 つ（RGB を同じ値にする）か 3 つで、0〜1 に収める。`Kd` が無ければ白（Blender は、基本色にテクスチャを貼った材質には `Kd` を書かない）
- `map_Kd`: `.mtl` のフォルダからの相対パス（区切りは `/` でも `\` でもよく、空白を含んでもよい。前後の `"` は外す）。`-o`、`-s` などの選択肢は使わずに読み飛ばす（`.mtl` ごとに Warn を 1 回）。ルートの付いたパス（`C:/...`、`/...`）は読めない（Error。Blender の書き出しで Path Mode を Relative にする）。`..` で `Assets` の外に出るパスは、`LoadTexture` と同じく Error になる
- `mtllib`: `.obj` のフォルダからの相対パス（何行あってもよい。行の残り全部を 1 つの名前にするので、空白を含んでもよい。前後の `"` は外す）。同じ名前の材質が 2 つの `.mtl` にあれば、先に読んだものを使う
- 文字: `.obj` と `.mtl` は UTF-8 で書く（Shift-JIS などは対象にしない）。テクスチャの名前は日本語や中国語でもよい。材質の名前はバイトのまま比べる。Shift-JIS では、名前によってファイル全体が読めない（2 バイト目が `\` と同じ値の字があると、行の継続とみなす）。`#` を含む名前とパスは読めない（注釈とみなす）
- アルファ: 基本色のアルファ（`d`、または `1 - Tr`）が 0 以下の Material は描かない（MMD の表情の材質のように、アルファで出し入れするもの）。`FindMaterial` で探して A を 0 にすれば、そのサブメッシュは描かれなくなる。0 < A < 1 は、不透明の物を描いた後に、後ろの色と混ぜて描く（「Material の描き方（両面、切り抜き、半透明）」の節）。Game が作った Material も同じで、`Engine::Vector4()`（A が 0）の色で作った Material は描かれない
- テクスチャのアルファ: `map_Kd` のテクスチャに透ける画素（アルファが 255 でない画素）が 1 つでもある材質は、`Engine::AlphaMode::Blend` にする（A が 1 でも、テクスチャのアルファで後ろの色と混ぜて描く。MMD の表情の材質のように、なだらかなアルファで重ねる絵が、A を 0 から 1 にしたときにやわらかく出る）。透ける画素の無いテクスチャの材質と、テクスチャの無い材質は `Engine::AlphaMode::Opaque` のまま。`d` ではモードを変えない（`d` が 1 未満の材質は A で混ぜて描き、透ける画素の無いテクスチャか、テクスチャの無い材質なら、A を 1 に戻すと不透明で描く）。画像全体で調べるので、島の外だけが透明な画像の材質も混ぜて描かれ、深度を書かないので、物の中の前後が崩れることがある。そのときは、画像の島の外を不透明にして保存し直すか、`FindMaterial` で探して `SetAlphaMode(Engine::AlphaMode::Opaque)` にする（Debug 構成では、インスペクターのテクスチャの行に「（透ける画素あり）」が出て、「アルファの使い方」の欄で `Opaque` に直して試せる）
- 欠けたとき（どれも Error か Warn を出し、形は描く。1 つの原因につき 1 回だけ出す）:
  - `.mtl` が無い、読めない、形の誤り（行の番号を出す）、`mtllib` のパスがルート付きか `Assets` の外、`mtllib` の名前が正しくない UTF-8: その `.mtl` の材質は白
  - `usemtl` の名前が、どの `.mtl` にも無い（`mtllib` が無いときも）: その材質は白（数と最初の 3 つの名前を、Error に 1 回出す。読めなかった `.mtl` があるときは、その Error が原因を伝えるので出さない）
  - テクスチャが無い、読めない（同じテクスチャを指す材質がいくつあっても、Error は 1 回）、`map_Kd` のパスがルート付きか正しくない UTF-8（行の番号を出す）: 基本色だけで描く
  - 名前の空のサブメッシュ（最初の `usemtl` より前の面）: 白（ログは出さない）
  - `.obj` が読めない: `LoadMesh` と同じ Error を出し、空の `Model` を返す（そのまま MeshRenderer に渡してよく、何も描かない）
  - Warn: `d` が無く `Tr` でアルファを決めた材質（`.mtl` ごとに 1 回。`Tr` を不透明度の意味（`Tr 1` が不透明）で書くツールの材質は消えるので、`d` を書く）、`map_Kd` の選択肢
- Material の番号（MeshRenderer）: `SetMaterials` はサブメッシュの番号の順に 1 つずつ設定する。番号の無いサブメッシュと nullptr の番号は 0 番の Material で描き、0 番も無ければ描かない。`SetMaterial`（1 つ）は一覧を 1 つにするので、全部のサブメッシュがその Material で描かれる。サブメッシュより後ろの Material は使わない
- 描く順: 不透明の物は、Material を作った順に描く（1 つのモデルの中は、`.mtl` ではなく `.obj` の材質の順）。実行中に新しく作った Material に替えた番号は、不透明の物の最後に描かれる。深度は LESS_EQUAL で比べるので、同じ位置に重ねた不透明の面では、後に作った Material が勝つ（替えた番号は、重ねた材質の上に出る）。混ぜて描く物（A が 1 未満か `Engine::AlphaMode::Blend`）は、不透明の物を全部描いた後に、物ごとにカメラから遠い順で描き、1 つの物の中はサブメッシュの番号の順（`.obj` の材質の順）のまま描く
- `.mtl` の無い OBJ に、自分で作った Material を付けるなら、`LoadMesh` を使う
- 簡易にしているところ（PMX の材質は「モデル（PMX）」の節）: `.mtl` から読むのは `Kd`、`d`、`Tr`、`map_Kd` だけ（鏡面、放射、法線のマップ、PBR の値、トゥーン、スフィア、輪郭線、`map_Kd` の選択肢は使わない）。`.mtl` には両面、切り抜き、混ぜ方の語が無いので、`LoadModel` の Material はいつも片面で、切り抜きにしない（両面の材質は裏から見ると抜け、テクスチャのアルファで画素を捨てない。両面と切り抜きは、`FindMaterial` で探して設定する。「Material の描き方（両面、切り抜き、半透明）」の節）。アルファの使い方（`Engine::AlphaMode::Opaque` か `Engine::AlphaMode::Blend`）は、テクスチャに透ける画素があるかだけで決める（`map_d` は読まない）。`.mtl` は `LoadModel` のたびに読み直し、読めなかったことは覚えない（ログも毎回出る）。Material の名前の登録簿は無い。大きなテクスチャ（4096 × 4096 など）も、そのままミップ付きで読む

### モデル（PMX）

- 読めるもの: MMD の PMX 2.0 と 2.1 の、頂点（位置、法線、UV、エッジ倍率（輪郭線の太さに掛ける））、面、テクスチャの表、材質、頂点の重み（BDEF1/2/4。SDEF は BDEF2、QDEF は BDEF4 として読み、Warn を出す）と骨（`Engine::Animator` でポーズを置くと、スキンして描く。この節の「骨とスキン」）、モーフ（頂点、材質、グループ。ほかの種類（骨、UV、追加 UV、フリップ、インパルス）は名前だけを持ち、数えて Warn を出す）と、表示枠の「表情」の並び（モーフの表は `Mesh::FindMorphs()`。モーフの無いモデルと骨の無い Mesh は空。`Engine::Animator` の `SetMorphs` に渡すと、重みで当たる。この節の「骨とスキン」の「表情（モーフ）」）、剛体（形、大きさ、位置、向き、付く骨、衝突のグループと当たるグループの印、質量、移動と回転の減衰、反発、摩擦、演算）とジョイント（つなぐ 2 つの剛体、位置、向き、移動と回転の制限、移動と回転のばね）（物理の表は `Mesh::FindPhysics()`。剛体の無いモデルと骨の無い Mesh は空。剛体とジョイントは、骨、モーフ、表示枠の節が読めたときだけ持つ）。骨の節が壊れたファイルは、Error を出して骨とモーフと物理の表無しで読む。モーフの節が壊れたファイルは、Error を出してモーフと物理の表無しで読む。表示枠の節が壊れたファイルは、Warn を出して、表情の並びを、当てる種類（頂点、材質、グループ）のモーフの番号の順にし、剛体とジョイントは読まない（物理の表無し）。剛体とジョイントの節が壊れたファイル（表示枠の節の直後で終わるファイルも）は、Error を出して物理の表無しで読む。柔らかい体（2.1）は読まない（ジョイントの後で読むのをやめるので、その後ろの節だけが壊れたファイルも読める）。文字は UTF-16 と UTF-8 のどちらでもよく、番号の大きさ（1、2、4 バイト）もどれでもよい
- `LoadModel(path, toonShader)` で、形と、材質ごとの Material を読む。Game は GameMain から受け取る Toon のシェーダーを渡す（Lit を渡しても読めるが、トゥーンとスフィアは使われない。輪郭線は出る）。`LoadMesh` は形だけを読む。Mesh は PMX の材質ごとのサブメッシュに分かれ、順は PMX の材質の順

```cpp
// m_toonShader は、DemoScene と同じく GameMain から受け取る Toon のシェーダー
Engine::Model hero = assets.LoadModel("Models/Hero/Hero.pmx", m_toonShader); // 形と、PMX の材質の値（両面、トゥーン、スフィア、輪郭線など）が入る
if (Engine::Material* face = hero.FindMaterial("顔")) {                      // PMX の材質の日本語の名前（UTF-8）で探す
    face->SetOutlineSize(0.3f);                                              // 直したい所だけ、setter で直す
}
```

- 骨とスキン: PMX の Mesh は骨の表（`Mesh::FindSkeleton()`。骨の無い Mesh は空）も持つ。同じ GameObject に `Engine::Animator` を付け、`SetSkeleton` で同じ骨の表を渡すと、MeshRenderer が Animator の骨の行でスキンして描く（Animator が無いか、骨の表が違えば、スキンせずに描く。Animator を付けない物の描き方は変わらない）

```cpp
Engine::Model doll = assets.LoadModel("Models/PmxDoll/PmxDoll.pmx", m_toonShader);
Engine::GameObject& object = CreateObject("Doll");
Engine::Animator& animator = object.AddComponent<Engine::Animator>(); // 骨のポーズを持つ。隣の MeshRenderer は、この行でスキンして描く
animator.SetSkeleton(doll.m_mesh != nullptr ? doll.m_mesh->FindSkeleton() : nullptr); // 読めなければ骨無し（SetSkeleton(nullptr)）
animator.SetMorphs(doll.m_mesh != nullptr ? doll.m_mesh->FindMorphs() : nullptr);     // モーフの表（SetSkeleton の次に。重みは全部 0 で始まる）
Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
renderer.SetMesh(std::move(doll.m_mesh));
renderer.SetMaterials(std::move(doll.m_materials));
if (const std::optional<std::uint32_t> arm = animator.TryGetBoneIndex("左腕")) { // 骨の日本語の名前（UTF-8）で探す
    // 左腕を上げる（このフレームワークの軸では Z の周りの負の角度。MMD の Z +60 度に当たる）
    animator.SetBoneRotation(*arm, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(-60.0f)));
}
if (const std::optional<std::uint32_t> blink = animator.TryGetMorphIndex("まばたき")) { // モーフの日本語の名前（UTF-8）で探す
    animator.SetMorphWeight(*blink, 1.0f);                                               // 目を閉じる（ふつうは 0〜1。次の LateUpdate で当たる）
}
```

  - ポーズ: `SetBoneRotation` と `SetBoneTranslation` で、骨ごとに、休みの姿勢からの回転と移動（親の空間。骨の休みの位置が回転の中心）を置く。`ResetPose` で全部の骨を休みの姿勢に戻す。骨は名前（同じ名前が 2 つ以上なら番号の小さい方）か PMX の番号で指す
  - 時間: ポーズは Update で置く。Animator は LateUpdate で、ポーズが変わったときだけ計算し（物理で揺らす物は毎フレーム。この節の「揺れもの」）、描くときはそのフレームの値になる（ほかの Component の LateUpdate で置くと、付けた順によっては 1 フレーム遅れる）。Animator を無効にすると、最後に計算したポーズのまま描く。モーションのキーのある骨は、Animator が LateUpdate の最初にモーションの値で置き換えるので、Update で置いても効かない（この節の「モーション（VMD）」）。モーションの時刻は Time の倍率を掛けた deltaTime で進み、Animator を無効にすると止まる
  - 角度の軸: 回転は、このフレームワークの軸（Transform と同じ）。MMD の値とは x と z の符号が逆になる（MMD で左腕を Z の周りに +60 度上げる回転は、Z の周りの -60 度）
  - 回転の付与（D 骨など）と変形階層の順は当てる
  - IK: 足ＩＫ、つま先ＩＫ などの IK は、計算の順で IK の骨の番に CCD で解く（足ＩＫ の骨を動かすと、足首が付いてきて、ひざが曲がる。D 骨は付与で付いてくる）。読み込んだモデルの IK は、既定で全部 on。IK の骨ごとに `SetIkEnabled` で切れ（`if (const std::optional<std::uint32_t> ik = animator.TryGetBoneIndex("左足ＩＫ")) { animator.SetIkEnabled(*ik, false); }`。切った IK のリンクは骨のポーズ（FK）のまま動く）、`IsIkEnabled` で読む。`SetSkeleton` は全部を on に戻すので、`SetIkEnabled` は `SetSkeleton` の後に書く。`ResetPose` はポーズだけを戻し、IK の on/off は変えない。IK が解いている間、IK のリンクに置いた回転は、ひざ（1 つの軸だけに角度の制限があるリンク）では最初の 1 回の向き（どちらへ、どれだけ回すか）にだけ効き（ひざの角度は 0 から解く）、ほかのリンク（足など）では解き始めの値になる。ポーズも on/off も変わらないフレームでは解き直さない（同じ入力からはいつも同じ結果になる）
  - 表情（モーフ）: `SetMorphs` に Mesh のモーフの表（`Mesh::FindMorphs()`）を渡し、`SetMorphWeight(番号, 重み)` で重みを置く（番号は PMX のモーフの番号。`TryGetMorphIndex` で日本語の名前（UTF-8。同じ名前が 2 つ以上なら番号の小さい方）から引き、`GetMorphWeight` で読む）。`SetMorphs` は全部の重みを 0 にするので、重みは `SetMorphs` の後に置く（`SetSkeleton` はモーフの表と重みを変えないので、`SetSkeleton` の次に `SetMorphs` を呼ぶ）。重みは有限の値ならそのまま受ける（0〜1 の外も。有限でない値と範囲の外の番号はアサートで止まり、何もしない）。`ResetPose` は重みを変えない。重みはポーズと同じく Update で置き、Animator が LateUpdate で、重みが変わったときだけ当てる（変わらないフレームは、差分の足し直しも GPU への写しもしない）。モーションにキーのあるモーフは、コードで置いた重みよりモーションの重みが勝つ（この節の「モーション（VMD）」の「モーフ」）
  - モーフの種類: 頂点モーフ（位置に、差分 × 重みを足す。法線は変えない）、材質モーフ、グループモーフ（子のモーフに「グループの重み × 子の重み」を配る）。ほかの種類（骨、UV、追加 UV、フリップ、インパルス）は、重みを置いても何も変わらない
  - 頂点モーフ: Animator が差分を足した列（`Engine::MorphOffsetStream`。物ごと）を持ち、MeshRenderer が描く要求に貸す。スキンの版のシェーダー（LitSkinnedVS、OutlineSkinnedVS）が、スロット 3 の差分を位置に足してからスキンする（輪郭線も付いてくる）。GPU への写しは、描くときに、差分が変わったときだけ行う
  - 材質モーフ: 同じ GameObject の MeshRenderer の Material（`MeshRenderer::GetMaterials()` の番号。番号が無いか nullptr の材質には当てない）の、基本色（RGBA）、輪郭線の色（RGBA）、輪郭線の太さだけに当てる（反射色、環境色、テクスチャ・スフィア・トゥーンの係数は使わない）。値は 元の値 × 乗算 + 加算 で、乗算はモーフの経路（直に置いた重みと、グループの重み × 子の重みのそれぞれ）ごとに「1 から値への補間」を掛け、加算は 値 × 重み を足す。基本色の A と輪郭線の色の A は 0〜1 に、太さは 0 以上に収める（A が 1 未満になれば混ぜて描き、0 なら描かない。MMD の表情の材質と同じ）。元の値は、その材質に効く材質モーフの重みが全部 0 の状態から変わるときに Material から写して覚え、効く重みが全部 0 に戻ったとき、`SetMorphs` を呼んだとき、当てる条件が外れたとき、Animator を取り除いたときに書き戻す。効いている間に Game とインスペクターでその 3 つの値を直しても、重みが変わると、覚えた元の値から作り直した値で上書きされ、書き戻すときも覚えた元の値に戻る（効いていない間は触らない）。1 つの MeshRenderer の 2 つの番号に同じ Material を置いても、二重には当たらず、書き戻すと元の値に戻る（当てる値は後の番号のものになる）。1 つの Material を 2 つの物で共有すると、片方の表情がもう片方にも移り、書き戻しても元の値に戻らないことがある（`LoadModel` は呼ぶたびに Material を作るので、ふつうは起きない）
  - モーフを当てる条件: 頂点モーフも材質モーフも、MeshRenderer の Mesh の骨の表とモーフの表が、どちらも Animator に渡したものと同じときだけ当たる（`Animator::CanApplyMorphsTo`。片方だけが効く形にはならない。`SetSkeleton` で別の骨の表にするか、`MeshRenderer::SetMesh` で別の Mesh にすると、材質は元の値に戻り、合う形に戻すと当て直す）
  - インスペクター（Debug 構成）: Animator の欄で、骨の数、骨を選ぶ欄（「番号: 名前」）、選んだ骨の親、変形階層、付与、IK（IK の骨なら、ターゲット、回数（256 を超えれば「256 で止める」）、単位角、リンクごとの骨と角度の制限の文、「IK を解く」の欄、前の計算（回数と残りの距離。off ならターゲットとの距離）。モーションが on/off を決める IK の骨なら「この IK の on/off はモーションが決める（欄で直しても、次のフレームに戻る）」。データが使えない IK の骨なら、解かないことの 1 行。on の IK のリンクなら、欄の回転が解き始めにしか効かないことの 1 行）、回転（度）、移動（移動できる骨だけ）を出して直せる。「骨を線で出す」で、骨から親への線と、選んだ骨の軸を出す（既定は off）。モーションを付けているときだけ、モーションの名前とパス、トラックの数（当たった数）、キーの数、長さ（フレーム）、骨に無い名前（あれば数とキーの数と最初の 5 つ）、IK の on/off のトラックの数（あるときだけ。当たった数）、モーフのトラックの数（あるときだけ。当たった数と、モーフに無い名前（あれば数とキーの数と最初の 5 つ））の文と、「再生する」「フレーム」「ループ」「速さ」（−4〜4。負は逆に再生する）の欄を出し、選んだ骨がモーションで動く骨なら「この骨はモーションが動かす（欄で直しても、次のフレームに戻る）」を出す。`CrossFadeMotion` で混ぜている間は、モーションの欄の前に「混ぜ: 前のファイルの名前（割り込みの後は「混ぜ始めの姿勢」）→ 次のファイルの名前（外す途中は「なし」）、重み、経過と混ぜる秒数」の 1 行を出す（外す途中は、この 1 行だけ）。混ぜている骨・IK・モーフにも「モーションが動かす」の文を出す。モーフの表を渡しているときだけ、モーションの欄の後（骨を選ぶ欄の前）に「モーフ: N 個」と、表情の並び（PMX の表示枠の「表情」の順。表示枠が無いか壊れていれば番号の順）の、当てる種類（頂点、材質、グループ）のモーフの重みの欄（0〜1。名前は訳さない）を出して直せる。モーションが動かすモーフの欄の後には「このモーフはモーションが動かす（欄で直しても、次のフレームに戻る）」を出す。物理の表を渡しているときだけ、表情の欄の後（骨を選ぶ欄の前）に、物理の欄を出す（この節の「揺れもの」）。MeshRenderer の欄には、Animator があるときだけ、スキンして描くか（骨の数）、骨が合わないのでスキンしないかの 1 行が出る
- モーション（VMD）: MMD の VMD（`Vocaloid Motion Data 0002`）の骨のキー、モーフのキー（表情の重み）、表示/IK の節の IK の on/off を `AssetManager::LoadMotion` で読み（拡張子は `.vmd`。パスの決まりは `LoadTexture` と同じ。同じファイルが使われている間は、同じ `Engine::MotionClip` を返す）、同じ GameObject の Animator に `SetMotion` で付けて、`PlayMotion` で再生する

```cpp
// 骨のキーを骨の名前で、モーフのキーをモーフの名前で（どちらも cp932 の先頭 15 バイト）結びつける（モデルに無い名前は Warn を 1 回出し、そのキーは使わない）
animator.SetMotion(GetServices().GetAssetManager().LoadMotion("Models/PmxDoll/PmxDollWave.vmd"));
animator.SetMotionLooping(true); // 既定は false（最後のフレームで止まる）
animator.PlayMotion();           // SetMotion だけでは始まらない（0 フレームで止めたまま、キーのある骨とモーフに置く）
```

  - 再生: `PlayMotion`（ループしないモーションが再生の向きの終わりにいれば、反対の端から（速さが 0 以上で最後のフレームにいれば 0 フレームから、負で 0 フレームにいれば最後のフレームから）。モーションが無ければ何もしない）、`PauseMotion`（時刻はそのまま）、`IsMotionPlaying`。時刻はフレーム（30 fps。小数可）で、`SetMotionFrame` と `GetMotionFrame`（0〜最後のフレームに収める。最後のフレームは、全部のキー（表示/IK とモーフのキーも含む）の最大のフレーム）。0 フレームに戻して止めるなら、`PauseMotion()` と `SetMotionFrame(0.0f)` の 2 行。`SetMotionLooping(true)` で、最後のフレームに着くと 0 に戻って続ける（既定の false では、最後のフレームで止まり、`IsMotionPlaying` が false になる）。`SetMotionSpeed`（既定は 1。0 なら進まない）。`SetMotion` は時刻を 0 にして止め、`SetMotion(nullptr)` で外す。`FindMotion` は付けているモーション（無ければ nullptr）
  - 時間: 時刻は、LateUpdate のたびに、Time の倍率を掛けた deltaTime × 30 × 速さ のフレームだけ進む（速さが負なら戻る。`Engine::Time::SetTimeScale(0.0f)` で止まる。Animator を無効にしても止まる）
  - 逆再生: `SetMotionSpeed` に負の値（`-1.0f` など）を渡すと、逆に再生する。ループするモーションは、0 フレームの手前で最後のフレームの側へ回って続ける（ループの継ぎ目なので、揺れものの剛体は置き直さない）。ループしないモーションは 0 フレームで止まり、`IsMotionPlaying` が false になる。そこで `PlayMotion` を呼ぶと、最後のフレームから逆に再生する（剛体を骨の姿勢へ置き直す）。同じ時刻なら、前向きに着いても逆向きに着いても同じポーズと重みになる
  - 混ぜ（クロスフェード）: `CrossFadeMotion(motion, 秒数)` で、今の姿勢から次のモーションへ、前のモーションを進めながら、決めた秒数で混ぜて切り替える。次のモーションは再生の向きの始め（速さが 0 以上なら 0 フレーム、負なら最後のフレーム）から再生を始める（`SetMotion` と違い、`PlayMotion` は要らない）。`nullptr` を渡すと、今のモーションが動かしている骨・IK・モーフを休みの値へ混ぜてから外す。0 秒は、`SetMotion` の後に、時刻を再生の向きの始めに置いて `PlayMotion` を呼ぶのと同じ（剛体も置き直す）。負と有限でない秒数はアサートで止まり、何もしない。`IsMotionCrossFading` で混ぜている途中か、`GetMotionCrossFadeWeight` で次のモーションの重み（0〜1。混ぜていなければ 1）を読む

```cpp
// 今のモーションから人形の手を振るモーションへ、0.5 秒で混ぜる（前のモーションの動きは、混ぜている間も進む。髪とスカートの揺れは途切れない。
// 速さとループは Animator の値のまま、次のモーションに効く）
animator.CrossFadeMotion(GetServices().GetAssetManager().LoadMotion("Models/PmxDoll/PmxDollWave.vmd"), 0.5f);
animator.CrossFadeMotion(nullptr, 0.5f); // 0.5 秒で休みの姿勢へ混ぜて、モーションを外す
```

    - 重み: 経過の秒数 ÷ 混ぜる秒数（線形）。経過は Time の倍率を掛けた deltaTime を足した物で、モーションの速さは掛けない（倍率 0 と、Animator を無効にしている間は進まない）
    - 混ぜる物と値: 両方のモーションにキーのある骨とモーフは、前のモーションのその時刻の値から次のモーションの値へ混ぜる（回転は球面の線形補間で短い方を回り、移動とモーフの重みは線形）。前のモーションだけにキーのある物は、休みの値（回転なし、移動 0、モーフ 0。`SetMotion` で付け替えたときに戻る値と同じ）へ混ぜる。次のモーションだけにキーのある物は、混ぜ始めの値（呼んだときにコード、`BoneSwing`、インスペクターが置いていた値）から混ぜる（混ぜている間は、その骨とモーフにコードで置いた値は効かない）。どちらにもキーの無い物には触らない。移動は「移動できる」骨だけ。重みが 1 のフレームは、補間を通さずに次の値と休みの値を置き、前のモーションを外す
    - IK の on/off（混ぜられない）: 重みが 0.5 より小さい間は前の値、0.5 以上で次の値（前のモーションだけが on/off を決める IK は on へ。次のモーションだけなら、混ぜ始めの値から）。足ＩＫ などの IK の目標は、ふつうの骨と同じく混ぜるので、両方のモーションで IK が on なら、脚は混ぜた目標へ付いてくる
    - 揺れもの: 0 秒より長い混ぜでは、剛体を置き直さない（`SetMotion` の付け替えと違い、揺れが途切れない）
    - ほかの口: `PlayMotion`、`PauseMotion`、`SetMotionFrame`、`SetMotionLooping`、`SetMotionSpeed` は、次のモーションにだけ効く（前のモーションは、混ぜ始めの時刻、再生の状態、速さ、ループのまま進む。次のモーションの速さとループは、呼ぶ前の値を引き継ぐ）。混ぜている間の `SetMotion` は、混ぜをやめ、次と前のどちらかが動かしていた骨・IK・モーフを全部、休みの値に戻してから付け替える。`SetSkeleton` と `SetMorphs` は混ぜを終える（前のモーションだけが動かしていた物は休みの値になる）。`ResetPose` は混ぜ始めの値を変えない
    - 割り込み: 混ぜている途中にもう一度 `CrossFadeMotion` を呼ぶと、その時の姿勢（前のフレームに置いた、混ぜた骨・IK・モーフの値。同じフレームの Update でコードが置いた値は使わない）を凍らせて混ぜ始めの値にし、前のモーションを外す（3 本目は持たない。凍らせた物のうち、新しい次のモーションにキーの無い物は休みの値へ混ぜる）。ただし、混ぜ始めから LateUpdate を 1 回も通っていない間（同じフレームに 2 回呼んだときと、Animator を無効にしている間）は、呼んだときの値（その Update でコードが置いた値も含む）を凍らせる
    - 重さ: 混ぜ始めに、全部の骨のポーズとモーフの重みを写し、混ぜる物の表を作る（毎フレームの確保は無い）。混ぜている間は重みが毎フレーム変わるので、止めている間も、ポーズの計算とモーフの書き直しが毎フレーム起きる
  - どちらが勝つか: モーションにキーのある骨は、Animator が LateUpdate の最初に、その時刻の値で置き換える（再生中も止めている間も、Update で置いた値、`BoneSwing`、インスペクターの値に勝つ）。キーの無い骨には触らないので、コードとインスペクターで置いた値のまま。移動のキーは、PMX の「移動できる」の印のある骨（センター、足ＩＫ など）にだけ置く（ほかの骨の 0 でない移動は置かず、Warn を出す）。`SetMotion` で付け替えると（nullptr も）、前のモーションが動かしていた骨だけを休みの値に戻す（回転は回転なし、移動は「移動できる」骨だけ 0）。骨をモーションから外したいときは `SetMotion(nullptr)` にする
  - IK の on/off: モーションの表示/IK の節に名前のある IK の骨は、骨のキーと同じく、Animator が LateUpdate の最初に、その時刻の on/off で置き換える（そのフレーム以前の最後のキーの値。最初のキーより前は最初のキーの値。補間しない。再生中も止めている間も、`SetIkEnabled` とインスペクターの「IK を解く」に勝つ）。名前の無い IK の骨は、コードとインスペクターの値のまま（DemoScene の人形の足ＩＫ の off は、人形の VMD に表示/IK のキーが無いので残る）。`SetMotion` で付け替えると（nullptr も）、前のモーションが on/off を決めていた IK の骨だけを on に戻す（コードで置いた off には戻らない）
  - モーフ: モーションのモーフの節に名前のあるモーフは、骨のキーと同じく、Animator が LateUpdate の最初に、その時刻の重みで置き換える（キーとキーの間は線形に混ぜる。VMD のモーフのキーには補間の曲線が無い。最初のキーより前は最初のキー、最後のキーより後は最後のキーの値。再生中も止めている間も、`SetMorphWeight` とインスペクターの重みに勝つ。重みが変わらないフレームは、差分の足し直しも GPU への写しも Material の書き直しもしない。ただし、モーションが動かすモーフに Game のコードが毎フレーム `SetMorphWeight` で別の重みを置くと、重みがフレームの中でモーションの値との間を行き来するので、見た目は変わらないのに、毎フレーム差分の足し直しと GPU への写し（材質モーフなら Material の書き直し）が起きる）。名前の無いモーフは、コードとインスペクターの重みのまま（DemoScene の人形の青白いとにっこり）。モーフのキーを結びつけるのは、Animator にモーフの表（`SetMorphs`）とモーションの両方があるときだけ。`SetMorphs` もモーションのモーフを新しい表に結び直すので、`SetMorphs` は `SetMotion` の前でも後でも呼べる（同じ結果になる）。`SetMotion` で付け替えると（nullptr も）、前のモーションが動かしていたモーフだけを重み 0 に戻す（コードで置いたほかのモーフの重みは残る）。重み 0 のキーが 1 つだけのモーフも、モーションを付けている間はずっと 0 になる（MMD と同じ。そのモーフをコードやインスペクターで動かすときは、モーションを外す）
  - 名前の照合: 骨の日本語の名前を cp932（Shift-JIS の Windows の形）にして先頭の 15 バイトに切り、VMD の骨の名前（cp932 の 15 バイト）とバイトで比べる（書き手が 2 バイトの字の途中で切った名前も当たる）。モーフも同じく、日本語の名前を cp932 の先頭 15 バイトに切り、VMD のモーフの名前（cp932 の 15 バイト）とバイトで比べる。表示/IK の節の IK の名前は、鎖のある IK の骨の名前を cp932 の先頭 20 バイトに切って比べる（IK でない骨の名前と、無い名前は Warn）。切った名前が 2 本以上の骨で同じなら、番号の小さい骨に当てる（Warn。モーフも、番号の小さいモーフに当てる）。cp932 にできない字（簡体字、波ダッシュ（U+301C）など）を含む名前の骨とモーフと、名前が空の骨とモーフは、どのトラックにも当たらない。似た名前（半角の `IK` と全角の `ＩＫ` など）では当てない。VMD のモデルの名前の欄は使わない（インスペクターに出すだけ）
  - 座標と補間: 読むときに、位置を (-x, y, -z) × 0.08、回転を (-x, y, -z, w) にする（PMX と同じ Y の周りの 180 度）。キーとキーの間は、VMD の補間の曲線（3 次 Bezier。移動の X、Y、Z と回転の 4 本。後ろのキーの曲線を使う）で補い、回転は球面の線形補間（短い方を回る）。最初のキーより前は最初のキー、最後のキーより後は最後のキーの値。インスペクターとコピーの角度は、このフレームワークの軸（MMD の値とは x と z の符号が逆）
  - 読めなかったとき: `LoadMotion` は、拡張子が `.vmd` でない、ファイルが無い、読めない、形の誤り（54 バイトより短い、先頭が `Vocaloid Motion Data 0002` でない（古い形の `Vocaloid Motion Data file` は専用の文）、骨のキーの数が残りの大きさを超える、骨の節の途中で終わる）なら、Error を出して nullptr を返す（パス、理由、バイトの位置。nullptr のまま `SetMotion` に渡してよく、何も付かない）。骨の節の後ろ（モーフ、カメラ、照明、セルフ影、表示/IK）が無いファイルと、節の境目で終わるファイルは、そのまま読める
  - Warn（読むのは止めず、直して使う。原因ごとに 1 回。数も出す）: 有限でない位置（0 にする）、有限でないか長さ 0 に近い回転（回転なしにする）、127 より大きい補間の値（127 にする）、有限でないモーフの重み（0 にする）、同じ骨・同じフレームのキーと、同じモーフの名前・同じフレームのキーと、同じ IK の名前・同じフレームのキー（ファイルの後の方を使う）、骨のキーもモーフのキーも IK のキーも 0（再生するものが無い）、骨の節の後ろの節の、数か節の途中で終わる（どの節か。そこから後ろは読まず、骨のキーと、切れる前に全部読めたモーフと表示/IK のキーを使う。モーフの節の途中で切れていれば、モーフのキーは使わない）。結びつけるとき（`SetMotion` と `SetSkeleton`）に、骨に無い名前（数、そのキーの数、最初の 5 つの名前）、どの骨にも当たらない、15 バイトで切って同じになる名前の骨に当たった、移動できない骨の 0 でない移動、IK の骨に無い IK の名前（数と最初の 5 つの名前）。モーフに結びつけるとき（`SetMotion` と `SetMorphs`）に、モーフに無い名前（数、そのキーの数、最初の 5 つの名前）、15 バイトで切って同じになる名前のモーフに当たった（数）、当てない種類（骨、UV など）のモーフに当たった（数。重みは置くが、何も変わらない）
  - 簡易にしているところ: 再生するのは骨のキー、モーフのキー、表示/IK の節の IK の on/off だけ（カメラ、照明、セルフ影の節は数で飛ばす。表示/IK の節の「表示」の値は使わない。IK の on/off は補間せず、モーフの重みは線形に混ぜる）。足ＩＫ のキーは IK の目標になり、IK が on なら脚が付いてくる（モデルの脚がモーションの元のモデルより短いと、足が足ＩＫ に届かない所や、つま先が床に少し沈む所がある）。読めるのは `Vocaloid Motion Data 0002` だけ。補間の物理の切り替えのバイトは使わない。名前は cp932 の先頭 15 バイト（IK の名前は 20 バイト）で比べる。移動のキーは「移動できる」骨にだけ置く。キーのある骨、キーのあるモーフの重み、表示/IK の節に名前のある IK の骨の on/off は、再生中も止めている間も、コード、`BoneSwing`、インスペクターの値を上書きする。モーションは 1 つの Animator で混ぜられるのは、全身の 2 本まで（`CrossFadeMotion`。上半身だけを混ぜるマスクと、足し算の層は無い。混ぜの重みは線形だけ。IK の on/off が違う 2 本を混ぜると、重みが 0.5 のフレームで脚が飛ぶ）。時刻は倍率を掛けた deltaTime で進み、1 フレームの deltaTime は 0.1 秒までなので、止まった後は遅れる（音には合わせない）。2^24 フレーム（155 時間）を超えるフレームは扱わない。再生中は、モーションが動かす骨の回転の欄が毎フレーム変わり、オイラー角の表し方が跳ねることがある。コピーは、モーションが動かす骨と、モーションが on/off を決める IK の骨の `SetIkEnabled` と、モーションが動かすモーフの `SetMorphWeight` を出さない（混ぜている間は、前のモーションが動かす物も出さず、混ぜている途中であることをコメントに書く）
- 揺れもの（PMX の剛体とジョイント）: PMX の Mesh は剛体とジョイントの表（`Mesh::FindPhysics()`。剛体の無いモデルと骨の無い Mesh は空）も持つ。同じ GameObject の Animator に `SetPhysics` で渡すと、Animator が LateUpdate で、剛体を物理エンジン Jolt Physics（「外部のライブラリ」）で動かし、髪やスカートなどの骨を剛体に合わせる（MMD に近い揺れで、同じ揺れではない。この項の「簡易にしているところ」）。ゲームの物理（`PhysicsSystem`、`Rigidbody`、`Collider`）とは別の物で、互いに当たらない

```cpp
animator.SetSkeleton(model.m_mesh != nullptr ? model.m_mesh->FindSkeleton() : nullptr);
animator.SetPhysics(model.m_mesh != nullptr ? model.m_mesh->FindPhysics() : nullptr); // 剛体とジョイントの表（SetSkeleton の後に。剛体の無いモデルは nullptr で、揺らさない）
```

  - 1 フレームの順: モーション → 物理の前の骨（付与と IK も）→ 骨に付いて動く剛体を骨の姿勢へ動かしながら、剛体を刻む → 物理で動く骨に剛体の姿勢を置き、その子孫と付与の先を計算し直す → 物理後変形の骨 → スキンの行（`ModelPose` の `EvaluateBeforePhysics`、`ApplyPhysics`、`EvaluateAfterPhysics` と、物ごとの世界 `ModelPhysicsWorld`）
  - 剛体の演算: 0（骨に付いて動く）は骨の姿勢に付いて動き、ほかの剛体を押す（押し返されない）。1（物理）は剛体の位置と回転を骨に写す。2（物理と骨の位置）は回転だけを骨に写し、骨の位置は今の親から計算した位置にする（親が物理で動けば、その結果から）。固定のジョイントの鎖で骨に付けた 1 と 2 の剛体（「ジョイントの写し方」の溶接）も、同じく剛体の姿勢を骨に写す（剛体が骨に付いて動くので、骨も付いて動く）。骨が -1 の剛体は骨 0 番に付く（物理で動く剛体でも、骨は動かさない）
  - どちらが勝つか: 物理で動く骨（演算 1 と 2 の剛体が付く骨）では、物理の結果が、モーション、Update で置いた値、インスペクターの値に勝つ（`GetBonePose`、インスペクターの回転と移動の欄、コピーの行は、置いた値のまま。`GetBoneModelMatrix` とスキンの行が物理の結果）。その子孫のうち剛体の無い骨（髪の先など）は、物理で動いた親に付いて動く（その骨の自分の回転と移動は、モーション、コード、インスペクターの値のまま効く）。演算 2 の骨の位置は、今の親から計算した位置（親が物理で動けば、その結果から）
  - 世界と単位: 物ごとに 1 つの小さな世界で、ほかの物の剛体とは当たらない。床も無い。世界の向きはモデルの空間のまま、長さは PMX の単位（1 単位 8 cm）。重力は 98 PMX の単位/s²（MMD と同じ。7.84 m/s²）で、向きは GameObject のワールドの回転から決める（寝かせた物でも、ワールドの下へ落ちる）。Transform の位置と大きさは使わず、Transform を動かしても揺れない（揺れるのは、モーションやコードで骨が動いたとき）
  - 刻み: 1/120 秒の固定の刻み。Animator が時間をためて、たまった分だけ刻む（60 Hz の画面ならおおむね 2 回、144 Hz なら 0 回か 1 回。1 フレームに 12 回まで。超えた分の時間は捨てる）。骨に付いて動く剛体は、刻みの時刻の骨の姿勢（前と今のフレームの間を補ったもの）へ動かす。物理で動く剛体の絵は、最後の刻みの姿勢を、その速度で余りの時間だけ前へ進めたもの（今のフレームの時刻にそろい、刻みが 0 回のフレームでも動く。MMD の Bullet と同じ形）。時間は Time の倍率を掛けた deltaTime（倍率 0 では刻まない）
  - 止めている間: 物理で揺らす物は、モーションを止めている間も毎フレーム刻むので、揺れが続き、落ち着いていく（物理で揺らさない物は、今までどおり、止めている間の計算が 0 回）。Animator を無効にすると、物理も止まる
  - リセット: 剛体を骨の姿勢へ置き直して速度を 0 にし、骨を止めたまま 30 刻み（0.25 秒）温めて、もう一度速度を 0 にする。`SetPhysics`、`SetSkeleton`、`ResetPose`、`SetMotion`、`SetMotionFrame`（時刻が変わったとき）、終わりからの `PlayMotion`（逆に再生するなら 0 フレームからの `PlayMotion`）、`SetPhysicsEnabled(true)`（off から on）、`ResetPhysics` の次の LateUpdate でする。ループの継ぎ目（逆向きも）と、0 秒より長い `CrossFadeMotion` ではしない（揺れが途切れない。0 秒の `CrossFadeMotion` はする）。骨に付いて動く剛体が 1 フレームで 1 m より大きく動いたとき（ループの継ぎ目で姿勢が大きく違うモーション、コードでの瞬間移動）と、剛体が有限でない姿勢になったとき（Warn を 1 回）もリセットする
  - on/off: `SetPhysicsEnabled(false)` で揺らすのをやめ、次の LateUpdate から物理なしで計算する（止めている間でも、物理の結果の行は残らない。揺れものの骨は親に固く付いて動く）。`IsPhysicsEnabled`（既定は true）、`GetPhysicsStepCount`（前のフレームの刻みの数）、`FindPhysicsWorld`（剛体の姿勢を読む口。テストとデバッグ用）
  - 調整の口（倍率）: Animator の `SetPhysicsDampingScale`（減衰）、`SetPhysicsLinearSpringScale`（移動のばね）、`SetPhysicsAngularSpringScale`（回転のばね）、`SetPhysicsRotationLimitScale`（回転の制限）で、揺れの柔らかさを好みで変えられる（`GetPhysicsDampingScale` などで読む）。既定はどれも 1 で、PMX の値のまま（MMD に近い揺れ）。倍率は、減衰と 2 つのばねは 0 以上、回転の制限は 1 以上の有限の値（外れた値はアサートで止まり、値を変えない）。setter は値を持つだけで、次の LateUpdate で、刻む前に物理の世界へ当てる（剛体を置き直さないので、揺れは途切れない。`SetPhysics` と `SetSkeleton` で作り直す世界も、この値で作る。物理の表が無い間と off の間も、値は持つ）。減衰の倍率は、剛体の移動と回転の減衰（「剛体の写し方」の換算をした値）に掛ける。下げると速度が残り、スカートなどがゆったり大きく揺れる（減衰 0.999999 の剛体は、1 刻みで残る速度が約 89% から、倍率 0.5 で約 95% になる）。減衰がちょうど 1 の剛体は、1 刻みで速度の「1 − 倍率」（負なら 0）が残る（倍率 1 では毎刻み速度が 0 なので、剛体 306 のモデルの帽子の花やリボンは、回っている間に傾いたままになりやすい（帽子の花の、物理なしの向きからのずれの平均は約 49 度）。倍率を下げると戻りやすくなる。帽子の花のずれの平均は、倍率 0.5 で約 40 度、0.2 で約 23 度、0.1 で約 13 度）。0 なら減衰なし。移動のばねと回転のばねの倍率は、ジョイントのばねの硬さに掛ける。下げると休みの姿勢へ引く力が弱まり、スカートなどが広がる。0 なら、そのばねを切る。回転の制限の倍率は、範囲のある回転の軸（下限 < 上限）の、Bullet と同じ向きに読んだ範囲を、広げる向きにだけ掛ける（下限は min(下限, 下限 × 倍率)、上限は max(上限, 上限 × 倍率)。固定と自由の軸は変えない。範囲は [−π, π] に収める。0 を含む範囲は両端が倍率倍になり、0 を含まない範囲（下限と上限が同じ符号）は、0 に近い端をそのままにして、遠い端だけが倍率倍になる。PMX の値で [10°, 30°] の軸は、倍率 2 で [10°, 60°] になる）。上げると髪がよく回って大きく揺れるが、MMD のデータ（PMX の回転の制限）から離れ、髪だけでなく、範囲のある軸の全部が大きく回る。剛体 306 のモデルで倍率 2 にすると、前髪の先の、物理なしの位置からのずれの平均が 4.5 cm から 8.0 cm になり、帽子の花の向きのずれの平均が約 49 度から約 71 度に増え、胸のリボンも大きく振れる（制限を大きく超える重りのような振れは戻らない。倍率 2 の制限からの外れの平均は約 3.4 度で、倍率 1 の約 3.3 度とほぼ同じ）
  - 剛体の写し方: 形は球（半径 = 大きさの x）、箱（半分の大きさ = 大きさ。角の丸みは 0.05 PMX の単位と、半分の大きさのいちばん小さい辺の小さい方）、カプセル（半径 = x、両端の球の中心の間 = y）。質量は PMX の値。慣性は MMD（Bullet 2.75）と同じ式（箱は箱のまま。カプセルは、局所の X と Z は半径、長さの向き（Y）は半径 + 両端の球の中心の間の半分に、0.04 PMX の単位の余白を足した値を半分の大きさとする箱。球は 0.4 × 質量 × 半径²）。箱と球は Jolt が形から求める慣性と同じで、カプセルはそれより大きく、ジョイントの周りに回りにくい。眠らせない。減衰は、PMX（Bullet）の、1 刻みごとに速度へ (1 − 減衰)^刻みの時間 を掛ける形に合わせる（減衰は 0〜1 に収める。1.0 ちょうどは毎刻み速度が 0 になり、重力でも落ちない。1 に近い 0.999999 なら、1 刻みで速度の約 89% が残り、重力の下の速さは約 6.7 PMX の単位/s で止まる。調整の口の減衰の倍率は、換算した値に掛ける）。摩擦と反発は、2 つの剛体の値の積（摩擦は 0〜10 に収める）。2 つの剛体は、互いのグループが相手の当たるグループの印にあるときだけ当たる。ジョイントでつないだ剛体どうしも、印が許せば当たる
  - ジョイントの写し方: 6 軸の拘束（Jolt の `SixDOFConstraint`）を休みの姿勢で作る。軸ごとに、下限 = 上限は固定、下限 < 上限は範囲、下限 > 上限は自由。回転の X はねじれ、Y と Z は振り（上下が非対称の範囲を持てるピラミッドの形。分ける順は Bullet と同じ）で、範囲は [−π, π] に収める。回転の制限は、MMD の物理（Bullet 2.75 の 6DOF）と同じ向きに読む: Bullet の角は B から見た A の回転（`btGeneric6DofConstraint` の角）、Jolt の角は A から見た B の回転で、回転の 3 軸とも符号が逆に効くので、回転の X・Y・Z の下限と上限を、符号を変えて入れ替えて Jolt へ渡す（[下限, 上限] → [−上限, −下限]。移動の制限は、どちらも A の枠で測るので、そのまま。物理の表は PMX の値のまま持ち、換えるのは Jolt へ渡す所（`ModelPhysicsWorld.cpp` の `ToJoltLimits`）だけ）。前提は、MMD が PMX の値をそのまま Bullet 2.75 に渡すこと（MMD の中は確かめられない。PMX の値をそのまま Bullet に渡す babylon-mmd の Bullet 版と MMDAgent-EX は、この向きになる）。剛体 306 のモデルでは、この読み方でスカートの縦のジョイント（回転の X が [0, 90〜100] 度）が外へ開く向きになり、MMD で再生したときに近い形に裾が広がる（逆の向きでは内へだけ回れて、休みの形より外へ開かない）。逆に見える材料もある: 同じモデルの後ろ髪は頭の側へだけ回れる向きになる（絵では物理なしに近い形にまとまり、頭へのめり込みは見えない）。別のモデルのスカートの横の輪は、内へだけ回れる向きになる。MMD では前が閉じて見える場面で、スカートの前の合わせ目が少し開く。逆に見えるモデルが見つかれば、`ToJoltLimits` の回転の 2 行を戻す。ばね（0 より大きい値の、固定でない軸）は、休みの姿勢へ引く力（力 = 値 × ずれ。減衰なし。向きによらない）。調整の口のばねの倍率はばねの値に掛け、回転の制限の倍率は、範囲のある回転の軸の、読んだ後の範囲を広げる向きにだけ掛ける（[−π, π] に収めるのは掛けた後）。6 軸とも固定のジョイントだけで演算 0 の剛体へつながる、演算 1 と 2 の剛体（その剛体を経てつながる物も）は、つながる元の剛体に休みの姿勢の形のまま付けて動かす（溶接。骨に付いて動く剛体として扱い、元の剛体の姿勢に、休みの姿勢での元の剛体からの相対の姿勢を重ねた所へ置く。自分の骨のモーションは使わない。Jolt の解き方では、固定のジョイントの鎖を固く保てず、髪の束などが倒れるため。MMD の Bullet では固定のジョイントもわずかに伸びるが、溶接した剛体は伸びない）。演算 1 と 2 の剛体どうしで、演算 0 の剛体に届かない固定の鎖は溶接しない。両方が骨に付いて動く剛体（溶接した剛体を含む）のジョイントは作らない。解きの反復は、1 刻みに速度 30 回、位置 8 回（Jolt の既定は 10 回と 2 回。根が重く先が軽い髪の束などの制限を守るための値で、MMD に寄せる値ではない）
  - 準備: Jolt のプロセスに 1 回の準備（`ModelPhysicsRuntime`。版の確かめ、型の登録など）は Application が持ち、Animator は物理の世界を作るときに `GetServices().GetModelPhysicsRuntime()` で借りる。準備に失敗しても Application は止まらない（Error を出し、Animator は揺らさない）
  - 揺らせないとき: 骨の表の骨の数が物理の表と違う、準備が初期化されていない、物理の世界を作れないときは、Error を 1 回出し、表は持つが揺らさない（物理なしで計算する）。剛体の組と接触が Jolt の容量（印で当たり得る組の数。64〜65,536）を超えたときは、原因ごとに Warn を 1 回出す（その接触は捨てられ、剛体が通り抜ける）
  - インスペクター（Debug 構成）: 物理の表を渡しているときだけ、Animator の欄の表情の欄の後（骨を選ぶ欄の前）に、「物理で揺らす」（on/off）と「剛体を線で出す」（既定は off。球、箱、カプセルの線を、PMX の演算ごとに、骨に付いて動く（演算 0）は青、物理は赤、物理と骨の位置は黄で出す。固定の鎖で骨に付けた（溶接した）剛体も、PMX の演算の色。揺らしていれば剛体の絵の姿勢、揺らしていなければ骨の姿勢。ジョイントの線は出さない）の欄、調整の口の「減衰の倍率」「移動のばねの倍率」「回転のばねの倍率」（0〜2）と「回転の制限の倍率」（1〜3）の欄（どれも 0.01 ずつ動き、既定は 1.000。動かすと、剛体を置き直さずに、次のフレームから効く）と、「剛体 306（骨に付いて動く 42、物理 83、物理と骨の位置 181。うち固定でつないで骨に付けた 22）、ジョイント 333、刻み 2」の形の文（「うち」の後は溶接した剛体の数で、物理の世界を作ってあり、1 つ以上のときだけ出す。揺らしていなければ、刻みの代わりに「揺らしていない（off）」のように理由）を出す。コピーは、物理を off にしていれば `SetPhysicsEnabled(false)` の行を、調整の倍率が 1 でなければ `SetPhysicsDampingScale(0.7f)` の形の行を倍率ごとに出す（どれも貼れば効く行。既定の値（on と 1）の行は出さない。剛体とジョイントの表は Mesh から渡すので、`SetPhysics` の行は出さない）
  - 費用: 剛体 306、ジョイント 333 のモデルで、60 Hz の 1 フレーム（刻み 2 回）に、Release で約 5 ms（ポーズの計算を含む）、Debug で約 11 ms。リセットは 30 刻み温めるので、Release で約 60 ms、Debug で約 90 ms かかる（インスペクターの「フレーム」を動かしている間は、毎フレームかかる）。Debug 構成でも Jolt の .cpp は最適化する（「ビルドの設定」）。メモリは、物ごとの世界が作るときに 1 回だけ取る（Jolt の世界と、刻みの一時のメモリ。一時のメモリは、刻みのたびに接触の拘束の列を取る分を容量（当たり得る組の数）に合わせて先に取るので、1 組あたり約 0.5 KB。このモデル（12,106 組）で世界ごとに約 12 MB）
  - 簡易にしているところ: MMD に近い揺れで、同じ揺れではない（Jolt のジョイントは、ばね（本物のばね）が MMD の Bullet と違う。回転の制限をねじれ（X）と振り（Y と Z）に分ける形は、振りの Y か Z が固定なら Bullet と同じ範囲になるが、Y と Z の両方に範囲があるときは、振りをピラミッドの形で見るので、Bullet の範囲と少し違う。MMD の刻みの長さも確かめていない）。柔らかい体（2.1）は読まない。ジョイントの種類は見ず、どれも 6DOF ばねとして写す。下限 = 上限の軸は、値によらず休みの姿勢に固定する。0 以下のばねは使わない。物理で動く剛体の絵は、最後の刻みから前へ進めるので、当たりと制限の手前で最大 1 刻み分はみ出すことがある（次の刻みで戻る）。物理後変形の骨は、骨を動かす剛体があっても物理の結果を置かず、物理の後の計算（付与、ポーズ、IK）の値になる。物理後変形の IK の骨は、物理の後に解くときに、鎖の道と、解いた後に計算し直す骨（道に頭が入る IK なら髪など）を、ポーズと IK から計算し直すので、それらの骨では物理が勝たない。VMD の物理の on/off の印は使わない。床、人どうしの当たり、ゲームの Collider との当たりは無い。速い小さな剛体は、ほかの剛体を通り抜けることがある
- 座標の変換: PMX（MMD）は左手系で、モデルの前が -Z、1 単位が 8 cm。`LoadMesh` と `LoadModel` は、位置を (-x, y, -z) × 0.08、法線を (-x, y, -z) にする（Y の周りの 180 度。鏡にしないので、三角形の順と UV はそのまま）。そのため、モデルの前は `Transform::Forward()` と同じ向きになり、1 を 1 メートルとして置ける。頂点と面は、PMX の番号と順のまま（まとめも並べ替えもしない）。骨の休みの位置も、頂点と同じ (-x, y, -z) × 0.08 にする（付与の比はそのまま使う）。剛体とジョイントの位置も (-x, y, -z) × 0.08 にし、向き（PMX のオイラー角。Z → X → Y の順に回す）は、PMX の座標の向きの後に Y の周りの 180 度を掛ける（局所の軸は PMX と同じ物を指すので、剛体の大きさとジョイントの移動の制限は 0.08 倍だけで符号はそのまま、ジョイントの回転の制限とばね、質量、減衰、反発、摩擦は PMX の値のまま、物理の表に持つ。ジョイントの回転の制限は、物理の世界へ渡すときに、MMD の Bullet と同じ向きに読む（「揺れもの」の「ジョイントの写し方」））
- 材質の写し方（PMX の材質の 1 項目を、Material の 1 つの setter に写す）:
  - 名前（日本語の名前の欄）: サブメッシュの名前（`FindMaterial` で引く）。英語の名前の欄は使わない
  - 拡散色の RGBA: `SetBaseColor`（0〜1 に収める。A が 0.98 以上 1 未満なら 1 にする。A が 0 の材質は描かない）
  - フラグの bit0（両面）: `SetDoubleSided`。bit4（エッジ）: `SetOutlineEnabled`。エッジの色とサイズ: `SetOutlineColor`、`SetOutlineSize`
  - 通常のテクスチャ: `SetBaseColorTexture`（透ける画素（アルファが 255 でない画素）があれば `Engine::AlphaMode::Blend` にする。OBJ と同じ決め方）
  - スフィアのテクスチャとモード: `SetSphereTexture`、`SetSphereMode`（0 は `None`、1 は `Multiply`、2 は `Add`。3 のサブテクスチャと知らない値は `None`）
  - 自前のトゥーン: `SetToonTexture`。共有トゥーン（toon01〜10）: `.pmx` と同じフォルダに `toon01.bmp`〜`toon10.bmp`（番号 0 が `toon01.bmp`）があれば `SetToonTexture`。無ければトゥーン無し（陰が付かない）にし、`LoadModel` のたびに Warn を 1 回出す（使う材質の数と、置けば使われるファイルの名前）
  - 反射色と反射の強さ: `SetSpecularColor`（0〜1 に収める）、`SetSpecularPower`。反射の印は off のまま（「Material の描き方」の「反射」）
  - 環境色、メモは使わない
- 共有トゥーンの置き方: MMD の toon01〜10.bmp は、再配布を許す規約が見つかっていないので、コミットしない。使うときは、`Assets/Private/<名前>/` のモデルの `.pmx` の隣に置き、MMD の規約の文書（readme）も同じフォルダに置く（FW-AST-001。`Assets/Private/README.md`）
- テクスチャのパス: `.pmx` のフォルダからの相対パス（`\` 区切り、サブフォルダ、日本語や中国語の名前、`Assets` の中に留まる `..` も読める）。`Assets` の外へ出るパスとルートの付いたパスは、Error を出して読まない。無いテクスチャ、読めないテクスチャ（TGA など）は、それを指す材質がいくつあっても Error を 1 回出し、その材質は基本色だけで描く。通常とスフィアに同じテクスチャを使っても、読むのは 1 回
- 2 回目から: 材質の表（テクスチャのパスと材質の値。数 KB）も Mesh のキャッシュの項目が覚えるので、2 回目の `LoadModel` は `.pmx` を読まない（Material は呼ぶたびに作る）。材質の表は、Mesh が解放されても、同じパスを読み直すか AssetManager の Finalize まで残る
- 読めなかったとき: 形の誤り（先頭が `PMX ` でない、版が 2.0 と 2.1 以外、ファイルの終わりより先を読む、数が負か大きすぎる、頂点・面・材質の数が 0、知らない重みの種類、面の番号が範囲の外、材質の面の数の合計が合わないなど）があれば、ファイル全体を読まず、パス、理由、バイトの位置を Error に書く（`LoadMesh` は nullptr、`LoadModel` は空の `Model`。OBJ と同じ）
- Warn（読むのは止めず、直して描く。原因ごとに、ファイルごとに 1 回。数も出す）: 対になっていない UTF-16 のサロゲート（U+FFFD にする）、負か有限でないエッジサイズと頂点のエッジ倍率、有限でない色（どれも 0 にする）、有限でない反射色と、負か有限でない反射の強さ（0 にする）、拡散色の A が 0.98 以上 1 未満（1 にする）、スフィアのモードが 3 以上（使わない）、範囲の外のテクスチャの番号（無しにする）、材質のフラグの bit5〜7（頂点の色、点、線。三角形で描く）、9 より大きい共有トゥーンの番号（無しにする）、`.pmx` の隣に無い共有トゥーン（`LoadModel` が出す）。モーフの癖（モーフの節が読めたときだけ）: 当てない種類のモーフ（名前だけを持つ。種類ごとの数も出す）、4 より大きいパネルの番号（その他にする）、有限でない頂点の差分（0 にする）、材質モーフの有限でない拡散色・エッジの色・エッジサイズ（乗算は 1、加算は 0 にする）、材質モーフのテクスチャ・スフィア・トゥーンの係数（使わない）、有限でないグループの子の重み（0 にする）、グループのモーフを指すグループの子（入れ子と自分自身。使わない）。剛体とジョイントの癖（剛体とジョイントの節が読めたときだけ）: 3 以上の形（球にする）、3 以上の演算（骨に付いて動く物にする）、15 より大きい衝突のグループ（どの剛体とも当たらない物にする）、剛体の有限でない値（位置と向きは 0、形が使う大きさは 0.001 m、質量は 1、減衰、反発、摩擦は 0 にする）、形が使う大きさ（球とカプセルの半径、箱の 3 辺の半分）が 0.001 m より小さい（0.001 m にする）、物理で動く剛体の 0 以下の質量（骨に付いて動く物にする）、物理で動く剛体が、前の剛体と同じ骨に付く（その剛体は骨を動かさない）、剛体が -1 か、同じ剛体どうしをつなぐジョイント（使わない）、種類が 6DOF ばね（0）でないジョイント（6DOF ばねとして読む）、ジョイントの有限でない値（0 にする）
- 動作確認の DemoScene: 自作の `Assets/Models/PmxBall/PmxBall.pmx`（上の半球の材質「本体」と下の半球の材質「下」）を、Toon のシェーダーで `LoadModel` して、手前の下の 3 つの球の左に置く（Game のコードで材質の値を入れない）。球の左の側の輪郭線は、頂点のエッジ倍率で、左の端に向かって細くなり、左の端で消える。Debug 構成のインスペクターで `PmxBall` を選ぶと、Mesh の行に「サブメッシュ 2」が付き、「表示する Material」の欄に「0: 本体」と「1: 下」が出る。その上に、自作の `Assets/Models/PmxDoll/PmxDoll.pmx` の人形（骨 70 本。標準の骨の名前の 28 本で、脚の頂点は足D、ひざD、足首D にだけ重みがあり、D 骨は回転の付与で足、ひざ、足首についてくる。後ろに、頭の左右の髪の房 2 本（3 段）と、ひざ丈のスカート（12 列 × 3 段）の揺れものの骨 42 本）を Toon のシェーダーで読んで置き、読み込んだときのカメラの位置へ向ける。人形の 4 つの材質の輪郭線は、平均した法線で押し出す（`Material::SetOutlineAveragedNormalsEnabled` の既定の on。見本として `LoadModel` の後に Game のコードでも on にする。箱の形の手足、頭、髪の房の角でも、殻が割れず線がつながる。「Material の描き方」の節の「輪郭線」）。人形のモーフの表（まばたき、赤面、青白い、にっこり）も Animator に渡すが、コードでは重みを置かない（まばたきと赤面はモーションのモーフのキーで動き、青白いとにっこりは 0 のまま。まばたきとにっこりは同じ目の頂点を動かすので、両方を強く当てると目の箱が裏返る）。両方の足ＩＫ はコードで off にする（脚はコードのポーズ、`BoneSwing`、モーションの FK で動かすため。on にすると、足首が足ＩＫ（休みの姿勢の足首の位置）に引き戻され、右ひざの曲げと左脚の振りが消える）。コードで左腕を上げ（Z の周りに -60 度）、右ひざを曲げ（X の周りに 60 度）、Game の `BoneSwing`（`Source/Game/Components/`）で、右腕を上下に振り、頭を左右に回し、左足を前後に振る（2 秒で 1 往復）。さらに、自作の `Assets/Models/PmxDoll/PmxDollWave.vmd` を `LoadMotion` で読んで `SetMotion` で付け、ループで再生する（120 フレーム。4 秒でつながってループする）。モーションは、コードと `BoneSwing` が触らない骨だけを動かす（センターを上下させ、上半身をひねり、首をかしげ、上げた左腕の先で手を振り（左ひじ）、右ひじと左ひざを曲げる）ので、首と頭、右腕と右ひじ、左足と左ひざは、親子で重なって動く。モーションのモーフのキーで、2 秒ごとにまばたきし（43 フレームと 103 フレームで閉じる）、頭が赤面で赤くなっては戻る（60 フレームで重み 0.8）。どの骨も 0 フレームは休みの姿勢で、まばたきと赤面も 0 フレームは重み 0 なので、時間を止めた画面は、モーションを付ける前と同じ。インスペクターで `PmxDoll` を選び、Animator の欄で「右足」を回すと、右の脚が付け根から回る（右足D が付与でついてくる。右足にはモーションのキーが無いので、欄の値のまま残る。`BoneSwing` が揺らす右腕、頭、左足と、モーションが動かす 6 本の骨は、欄で直してもすぐ上書きされる）。Animator の欄の「再生する」を外すとモーションが止まり（`BoneSwing` の揺れは続く）、「フレーム」を動かすとポーズと表情が付いてくる。表情の欄（まばたき、赤面、青白い、にっこり）で「青白い」を 1 にすると、頭が青白くなる（まばたきと赤面はモーションが動かすので、欄で直しても次のフレームに戻る）。「左足ＩＫ」を選ぶと、IK の文（ターゲット 左足首、回数 40、単位角、リンクは左ひざ（ひざの平面）と左足（制限なし））と「IK を解く」の欄が出る。欄を入れると、左脚の振りと左ひざの曲げが消え、足首が足ＩＫ の位置に戻る（外すと元に戻る）。人形の剛体とジョイントの表（剛体 51: 頭、上半身、下半身、左右の太ももとすね、左右の上腕の 9 つは骨に付いて動き、髪の房 6 つとスカート 36 枚は物理で動く。ジョイント 78）も `SetPhysics` で Animator に渡すので、房は頭の振りに遅れて揺れ、スカートは前後に振る左足に押されて揺れる（「揺れもの（PMX の剛体とジョイント）」の項）。Animator の欄の物理の欄で、揺らすかどうかと調整の倍率を変えられ、「剛体を線で出す」で剛体の形が見える。Animator の欄の「速さ」を負にすると、モーションが逆に進む。人形には Game の `MotionSwitcher`（`Source/Game/Components/`。同じ GameObject の Animator のモーションを、選んだ物へ `CrossFadeMotion` で混ぜて切り替える Component の例）も付けてある。インスペクターでその欄の「モーション」を「なし」にすると、0.5 秒で、モーションが動かす 6 本の骨が休みの姿勢へ、まばたきと赤面が 0 へ混ざり（髪とスカートの揺れは途切れない。コードのポーズと `BoneSwing` の骨はそのまま動く）、「PmxDollWave」に戻すと 0 フレームから混ぜながら再生する。「選んだモーションへ始めから混ぜ直す」を入れると、再生している所から 0 フレームの姿勢へ混ぜて戻る（チェックは残らない）。「混ぜる秒数」（0〜2）で混ぜる長さを変えられる（0 にすると、`SetMotion` と同じく付け替えて、揺れものの剛体を置き直す）。起動したときは切り替えないので、絵は `MotionSwitcher` の無いときと同じ
- 簡易にしているところ: 読めるのは PMX の形、材質、重み、骨（IK を含む）、モーフ（頂点、材質、グループ）、表示枠の表情の並び、剛体とジョイントだけで（柔らかい体（2.1）は読まない。ジョイントの種類は見ず、どれも 6DOF ばねとして読む。剛体とジョイントのデータの癖は、知らない形は球、知らない演算と質量の無い物理の剛体は骨に付いて動く物、使えないジョイントは使わない、のように直して読む（Warn の項））、モデルは骨（FK、回転の付与、IK）で曲げられ、VMD のモーションの骨のキーで時間に沿って動かせる（足ＩＫ のキーでは IK で脚が付いてくる）。表情は、頂点と材質のモーフ（グループを含む）を、コードで置いた重みと VMD のモーフのキーの重みで当てる（VMD の範囲は「モーション（VMD）」）。揺れものは剛体とジョイントで揺れるが、MMD と同じ揺れではない（この節の「揺れもの」の「簡易にしているところ」）。頂点モーフは位置だけを動かし（法線は変えない）、材質モーフは基本色、輪郭線の色、輪郭線の太さだけに当てる（材質モーフのテクスチャ・スフィア・トゥーンの係数、反射色、環境色は使わない）。モーフはスキンして描く物にだけ当たる（骨が 1,024 本を超えて骨を持たない Mesh は、モーフも持たない）。追加 UV と SDEF の C・R0・R1 は読み飛ばす。IK は CCD で解く。角度の制限は 1 つの軸だけのもの（ひざ）を平面で回し、2 つ以上の軸の制限は制限なしとして解く（Warn）。ひざは平面の角度を 0 から解くので、解いた後のひざのローカルの回転は平面の角度だけになり、ひざのポーズ（コード、インスペクター、VMD のキー）は最初の 1 回の向きにだけ効く（平面の外の目標では、ひざのポーズで結果が少し変わる。目標が足首のすぐ近くでも、ひざは一度ほぼまっすぐになってから曲げ直すので、回数の少ない IK では届かないことがある）。ターゲットが IK の骨から 1e-5 m より近いフレームでは解かないので、ひざもポーズの回転のまま。1 回に回す角度は単位角 ×（リンクの番号 + 1）まで。回数は PMX の値と 256 の小さい方で、距離が良くならなければ、いちばん良かった値に戻して止める。届かない目標には届かないまま止まり、ログは出さない（インスペクターの「前の計算」に出る）。長い鎖の IK は重くなることがある。解いた後に作り直すのは、親子でつながる先に計算された骨だけ（付与だけでつながる骨は作り直さない）。IK の骨より先に計算され、IK のリンクを付与の元にする骨は、解く前の値を読む。移動の付与、ローカル付与、外部親は使わない（Warn）。固定軸とローカル軸は使わない。SDEF は BDEF2、QDEF は BDEF4 として描く（Warn）。BDEF4 の重みの和は直さない。骨は 1,024 本まで（超えたら Error で、動かない Mesh になり、モーフと物理の表も持たない）。親か付与の元が後に計算される骨は、前のフレームの値を使う（Warn）。物理後変形の骨は、ほかの骨を全部計算した後に、変形階層と番号の順に計算する。骨の節が壊れたファイルは、骨無しで描く（Error）。ポーズは Update で置く（ほかの Component の LateUpdate で置くと、1 フレーム遅れることがある）。インスペクターとコピーの角度は、このフレームワークの軸（MMD とは x と z の符号が違う）。インスペクターの回転の欄は、コードで回し続けている骨（`BoneSwing` が揺らす骨など）を選ぶと、毎フレーム読み直すので、欄で直してもすぐ上書きされる。物理の表を渡していない物と、物理を off にした物の揺れものの骨（髪、スカートなど）は、親に固く付いて動くので、脚や肩に刺さることがある。写るものを選んで外すこと（カリング）とポーズの範囲は無く、透明の物の並べ方は、ポーズによらず物の原点で測る。スフィアのモード 3（サブテクスチャ）は使わない。環境色は使わない（拡散色が 1 でない材質は、MMD より暗く出ることがある）。反射色と反射の強さは Material に入るが、反射の印は off のまま（MMD の反射は出ない）。共有トゥーンは `.pmx` の隣の `toonNN.bmp` だけを使う。拡散色の A が 0.98 以上 1 未満の材質は不透明として描き、0 < A < 0.98 の材質は混ぜて描く（MMD とは前後の見え方が違うことがある）。材質のフラグの地面の影、セルフ影、頂点の色、点、線は使わない。TGA のテクスチャは読めない（WIC が読めない）。大きさは 0.08 倍に固定（PMX の 1 単位を 8 cm とする）。名前は日本語の名前の欄だけを使い、メイリオに無い字（簡体字の一部など）はインスペクターで「?」になる。有限でない位置と UV、長さ 0 の法線は直さない

### Material の描き方（両面、切り抜き、半透明）

- 動作確認の DemoScene: 自作の `Assets/Textures/Lattice.png` を貼った格子の箱を、切り抜きと両面にして回し、A を 0.4 にした赤と青のガラスの箱を回す。自作の `Assets/Models/ToonBall/ToonBall.obj` の球を手前の下に 3 つ並べる（左は比べるための Lit で、やわらかい反射を付ける。真ん中は縁の光を足し、黒に近い輪郭線を付けた Toon。右はやわらかい陰を掛け、紺の太い輪郭線と、光の側の段の付いた白い反射と、縁のリムを付けた Toon。「反射」と「リム」の項目）。その左の PMX の球は「モデル（PMX）」の節。右奥の回る Marker（`SpinningMarker`）の青い鼻は、発光の強さを 1 にして光らせ、MainCamera のブルームでにじませる（発光の見本。左奥の止まった Marker の橙の鼻は光らない。「発光」の項目）。インスペクターで格子の箱（`LatticeCube`）の「アルファの使い方」を `Opaque` にしてから「発光の強さ」を上げ、「発光のマスク」を `BaseColorAlpha` にすると、格子の棒だけが光る（`Cutout` のままでは穴が捨てられるので、マスクの違いは見えない）
- 両面: `Material::SetDoubleSided(true)` で、裏の面も描く（既定は false で、裏を消す。表は時計回り）。PMX の材質のフラグ（bit0）と同じ意味
- 切り抜き: `Material::SetAlphaMode(Engine::AlphaMode::Cutout)` で、テクスチャのアルファ × 基本色の A が、切り抜きの境目（`Material::SetAlphaCutoff`。0〜1 で、既定は 0.5。範囲の外と有限でない値はアサートで止まる）より小さい画素を描かない。境目ちょうどの画素は描く。捨てた画素は深度も書かないので、穴から後ろの物が見える。柵や葉のように、アルファが 0 か 1 の絵に使う（なだらかなアルファの縁は、硬い縁になる）。既定の `Engine::AlphaMode::Opaque` は、アルファで画素を捨てない
- 半透明: 基本色の A が 1 未満の Material と、`Material::SetAlphaMode(Engine::AlphaMode::Blend)` の Material は、テクスチャのアルファ × 基本色の A で、後ろの色と混ぜて描く（乗算済みでないアルファ）。A が 0 以下なら、どのモードでも描かない。描くかと混ぜるかは毎フレーム決めるので、A を動かすと（フェード、MMD の材質のモーフ）、モードを変えなくても描き方が移る。`Engine::AlphaMode::Blend` は、A を 1 にしてもテクスチャのアルファで混ぜたい絵（なだらかなアルファで重ねる、MMD の表情の材質など）に使う（`LoadModel` は、テクスチャに透ける画素のある材質を `Engine::AlphaMode::Blend` にする）
- 混ぜて描く物の順と深度: 不透明の物を全部描いた後に、物ごと（MeshRenderer ごと）にカメラから遠い順で描く（距離は、物の原点のワールドの位置（`Transform::GetWorldPosition`。子の物は親の動きを含む）とカメラの間の長さ）。1 つの物の中は、サブメッシュの番号の順のまま描く。描画の層（`MeshRenderer::SetLayer`）は、不透明の物と混ぜて描く物の、それぞれの中の順だけを決める（層の小さい混ぜて描く物も、不透明の物の後に描く）。深度は LESS_EQUAL で比べ、書かない（不透明の物の奥では隠れ、混ぜて描く物どうしは消し合わない）。デバッグの線は、混ぜて描く物の上に出る
- OBJ の `LoadModel` は両面と切り抜きを選ばない（`.mtl` に語が無い）ので、Material はいつも片面で、切り抜きにしない（PMX は材質のフラグの bit0 で両面を決め、切り抜きにはしない）。アルファの使い方は、テクスチャに透ける画素（アルファが 255 でない画素）があれば `Engine::AlphaMode::Blend`、無ければ `Engine::AlphaMode::Opaque` にする（`d` が 1 未満の材質は、モードによらず A で混ぜて描く。「材質（.mtl）と LoadModel」の節の「テクスチャのアルファ」）。変えるときは `FindMaterial` で探して設定する。Game が作った Material の既定は、片面で `Engine::AlphaMode::Opaque`
- 標準のシェーダー: Material は、作るときか `LoadModel` に渡したシェーダーで描く。Engine の標準のシェーダーは、GameMain で `GetRenderSystem().GetStandardShader(...)`（`Engine::Application`）から取る。両面、切り抜き、半透明は、どちらのシェーダーでも同じに効く
  - `Engine::StandardShader::Lit`: テクスチャの色 × 基本色に、平行光源（ランバート）と環境光で陰影を付け、点光源とスポット（ランバート × 減衰。「光」の節）の光を足す。トゥーンとスフィアのテクスチャは使わない
  - `Engine::StandardShader::Toon`: MMD の標準の材質の式。基本色 × 光の色（1 で切る）× テクスチャの色に、スフィアのテクスチャ（`Material::SetSphereTexture`。ビュー空間の法線で読む）を `Material::SetSphereMode` で掛けるか（`Engine::SphereMode::Multiply`）足し（`Engine::SphereMode::Add`）、トゥーンのテクスチャ（`Material::SetToonTexture`。縦のランプで、上が光の側、下が影の側）を掛ける。ランバートの陰は付けず（陰はトゥーンだけで付くので、トゥーンの無い Material は平らに見える）、場面の環境光は使わない。スフィアは、既定の `Engine::SphereMode::None` と、スフィアのテクスチャの無い Material では使わない。頂点のシェーダーは Lit と同じ
  - テクスチャは t0（基本色）、t1（トゥーン）、t2（スフィア）に置き、無いものは 1×1 の白にする。サンプラーは s0（線形で繰り返す。基本色）と s1（線形で端を伸ばす。トゥーンとスフィア）の 2 つ
- 輪郭線: `Material::SetOutlineEnabled(true)` の Material は、OutlinePass が、頂点を法線の向きに押し出した殻を、表を消して（裏の面だけを）輪郭線の色（`Material::SetOutlineColor`。既定は (0, 0, 0, 1)。基本色の A は掛けない）で描く。PMX の材質のフラグ（bit4）、エッジの色、エッジサイズと同じ意味。どのシェーダー（Lit でも Toon でも）の Material にも描き、テクスチャは読まない（シェーダーは Engine の `Engine::StandardShader::Outline` で、Material には使わない）
  - 太さ（`Material::SetOutlineSize`。既定は 1。0 以上で、負の値と有限でない値はアサートで止まる）: 太さ 1 あたり、ワールドの長さ 4.6 mm（0.0046）と、画面の 2 px 分のワールドの長さの、大きい方だけ押し出す（近くではワールドの長さ、遠くでも 2 px。`EngineAssets/Shaders/ModelVertex.hlsli`（OutlineVS と OutlineSkinnedVS が include する）の `OUTLINE_WORLD_PER_SIZE` と `OUTLINE_MIN_PIXELS_PER_SIZE`）。法線はワールドで長さ 1 に直すので、物を拡大しても、輪郭線のワールドの太さは変わらない
  - 頂点ごとの倍率: PMX のモデルは、頂点のエッジ倍率も太さに掛ける（0 の頂点は押し出さないので、そこで線が消える）。OBJ と `MeshPrimitives` の形は倍率を持たず、全部の頂点が 1（材質の太さのまま）
  - 平均した法線（`Material::SetOutlineAveragedNormalsEnabled`。既定は true。false なら頂点の法線で押す（MMD と同じ））: true の Material は、殻を、頂点の法線の代わりに、同じ位置（どの成分の差も 1e-5 以下。`Engine::kOutlineNormalWeldDistance`）の頂点の法線を平均した向きに押し出す。法線の分かれる所（箱の角と辺、円柱の蓋の縁、髪の先、服の縁）でも殻が割れず、輪郭線がつながる。平均した向きと太さの倍率は、`Mesh::Create` が、どの Mesh にも 4 本目の頂点バッファとして作る（`Source/Engine/Graphics/OutlineNormals.h` の `BuildOutlineNormals`。OBJ、PMX、`MeshPrimitives` の形のどれも）。法線がなめらかにそろった所（球、PMX のモデルの大部分）は、印が on でも頂点の法線のまま（ビットまで同じ）
    - 殻の形: 太さに 1 / dot(平均した向き, 頂点の法線) の倍率（1〜2）を掛け、殻の面が、元の面の平面から太さの分だけ離れるようにする（殻は、面の平面から太さの分だけ大きい形になり、角は丸くならない）。そのため、斜めから見る硬い辺の線は、頂点の法線で押したときより太くなる。2 つの面の法線の間の角が 120 度を超える縁（面と面の間が 60 度より鋭い、とがった縁）など、内積が 0.5 未満の頂点は、倍率が 2 で止まり、その面の線は太さより細くなる。円柱は、側面の頂点がどれも蓋の縁と同じ位置にあるので、側面の殻全体が 45 度の向き（側面と蓋の法線の平均）に押し出される。3 つ以上の向きがばらばらな束では、頂点ごとに倍率が違い、殻が少しずれる（割れよりは小さい）
    - 平均しない束: 束の頂点の、平均した向きとの内積の最小が 0.25（`Engine::kOutlineNormalMinDot`）より小さい束（裏表の板や、ほぼ反対の向きを含む束）は、打ち消し合うので、束の全部を頂点の法線のまま（倍率 1）にする（そこでは割れが残る）
    - 材質の境目: 束は材質をまたいで作る（PMX は全部の材質が 1 本の頂点バッファを使う）。そのため、材質の境目の殻が閉じるのは、境目の両側の材質が on で、太さ（`Material::SetOutlineSize`）が同じときだけ。片側だけ on の境目は、すき間が小さくなるが残る（on の側の向きには、off の側の法線も入る）
    - 前提: 大きさが一様な拡大縮小だけ（今の輪郭線と同じ）。大きさの違う拡大縮小の物（例: (1.4, 0.1, 1.4) の箱）では、平均した向きが傾き、薄い向きの面の線が細くなるので、印を off のままにする。スキンの物は、休みの姿勢で平均した向きを骨で回す。頂点モーフは位置だけを動かすので、平均した向きは休みの姿勢のまま
    - PMX の `LoadModel` は off のまま（MMD は頂点の法線で押す）。割れを直したい材質と、それに接する材質をそろえて、Game のコード（`FindMaterial`）かインスペクターで on にする
    - 費用: 頂点ごとに 16 バイト（約 10 万頂点の PMX で約 1.6 MB）と、読み込むときの、頂点の数にほぼ比例する時間（約 10 万頂点の PMX で 30〜40 ms ほど。Release）。印が off の Material の物にもかかる
  - 描かないとき: 輪郭線が false、太さが 0、輪郭線の色の A が 0 以下、混ぜて描く Material（基本色の A が 1 未満か `Engine::AlphaMode::Blend`）。混ぜて描く物は深度を書かないので、殻の裏がシルエットの内側に見えてしまうため（`Material::ShouldDrawOutline` が、OutlinePass と同じ判定を返す）。輪郭線の色の A が 1 未満なら、後ろの色と混ぜる
  - 描く順: 影の絵（ShadowPass。「影」の節）→ 場面の的への切り替え（SceneTargetPass。ポストエフェクトが on のときだけ。「ポストエフェクト」の節）→ 不透明の物（OpaquePass）→ 空（SkyPass。カメラに SkyComponent があるときだけ。「空」の節）→ 輪郭線（OutlinePass）→ 混ぜて描く物（TransparentPass）→ 粒（ParticlePass。「パーティクル」の節）→ ポストエフェクト（PostEffectPass）→ 画面の 2D と字（SpritePass。UiImage か UiText があるときだけ。「2D / UI（画面の画像）」と「文字」の節）→ デバッグの線（DebugLinePass。Debug 構成）→ ImGui の窓（ImGuiPass。Debug 構成）。このパスを並べるのは `Source/Engine/Core/StandardRenderPasses.h` の `AddStandardRenderPasses` と `AddStandardDebugRenderPasses` で、並びの理由もそこに書く。輪郭線は深度を書くので、混ぜて描く物は、輪郭線の奥では隠れ、手前では輪郭線の上に混ざる

- 発光: `Material::SetEmissionStrength`（0 以上。既定は 0 で光らない。負の値と有限でない値はアサートで止まる）の Material は、Lit でも Toon でも、光と影（Toon はトゥーンも）を掛けた後の色に、材質の色（基本色 × 基本色のテクスチャの色）× 強さ を足す（`EngineAssets/Shaders/Emission.hlsli` の `ComputeEmissionPS`）。光の色、影、トゥーンのランプには左右されず、影の側でも同じだけ明るくなる。材質モーフで基本色が変わると、足す色も変わる
  - にじみ: 足した後の色（光と影の後の色 + 材質の色 × 強さ）が、カメラのブルームの閾値（既定 1。「ポストエフェクト」の節）を超えた所だけが、周りへにじむ。ブルームが off のカメラでは、明るくなるだけでにじまない。材質の色 × 強さ が閾値を超えれば、光の向きや影によらずどこでも光る。それより小さくても、光の当たる側では和が閾値を超えて光ることがあるので、強さが小さいと明るい側だけがにじむ（暗い色の材質、光の弱い場面、影の側ほど強さが要る）。動作確認の DemoScene の回る Marker の鼻は、青 1.0 × 強さ 1 で、足す色だけでは青がちょうど 1 だが、光の後の青（環境光の分 0.25 以上）に足すので、影の側でも閾値を超える
  - マスク（`Material::SetEmissionMask`。既定は `Engine::EmissionMask::None` で、材質の全体が同じ強さで光る）: `Engine::EmissionMask::BaseColorAlpha` にすると、基本色のテクスチャのアルファを強さに掛け、アルファの大きい所（模様）だけが光る（テクスチャの無い Material は全体が光る）。テクスチャのアルファは切り抜きと透明度にも使われたままなので、マスクに使う Material は、アルファの使い方を `Engine::AlphaMode::Opaque` にし、基本色の A を 1 にする（そのときだけ、アルファは発光だけに効く。`LoadModel` は、透ける画素のあるテクスチャの材質を `Engine::AlphaMode::Blend` にするので、`Opaque` に直す。A を下げる材質モーフやフェードの間は、アルファが透明度にも効き、光らない所が透ける）
- 反射（段の付いたスペキュラ）: `Material::SetSpecularEnabled(true)`（既定は false）の Material は、Lit でも Toon でも、光と影（Toon はトゥーンも）の後の色に、反射の色（`Material::SetSpecularColor`。RGB。既定 (1, 1, 1)）× 光の色 × 段 を足す（`EngineAssets/Shaders/Highlight.hlsli` の `ComputeSpecularPS`）。段は、Blinn-Phong の pow(N·H, 強さ)（`Material::SetSpecularPower`。0 以上。既定 30。大きいほど光る所が小さい）を、硬い段（0.17〜0.18 でほぼ 0 か 1 になる）となだらかな段（0〜0.64）で切り、やわらかさ（`Material::SetSpecularSoftness`。0〜1。既定 0 で硬い段）で混ぜた物。平行光源の反射は、光の当たらない側（N·L が 0 以下）と影の中には出ない（影の強さが 1 未満なら、その分だけ残る）。点光源とスポットごとにも、反射の色 × 光の色 × 段 × 減衰 を足す（`ComputeSpecularFromLightPS`。その光の当たらない側には出ないが、影は掛けないので、平行光源の影の中でも出る。「光」の節）。強さが 0 か、色の成分が全部 0 以下なら、何も足さない（負の強さと有限でない値、範囲の外のやわらかさはアサートで止まる）
  - 使い道: 髪の天使の輪、金属や濡れた面の光沢。加算のスフィアで反射の代わりをしている材質に on にすると、二重に光る
  - PMX: `LoadModel` は材質の反射色と反射の強さを入れるが、印は off のまま（MMD の見え方を変えない）。反射色が黒の材質は、on にしても色を入れるまで光らない
- リム（N·V）: `Material::SetRimEnabled(true)`（既定は false）の Material は、Lit でも Toon でも、視線と面が平行に近い縁に、リムの色（`Material::SetRimColor`。RGB。既定 (1, 1, 1)）× 光の色 × 段 を足す（`Highlight.hlsli` の `ComputeRimPS`）。段は、pow(1 − |N·V|, 鋭さ)（`Material::SetRimPower`。0 より大きい。既定 3。大きいほど縁が細い）を、硬い段（0.4 で切る）となだらかな段（0.2〜0.7）で切り、やわらかさ（`Material::SetRimSoftness`。0〜1。既定 0.5）で混ぜた物。影と光の向きは見ない（影の側の縁も光る）。両面の Material の裏の面も、表と同じに光る（|N·V| で見る）
  - 反射とリムの足した色は、1 を超えれば、ブルームが on のカメラでにじむ。平行光源の光の色が 0 の場面（平行光源の無い場面を含む）では、リムと平行光源の分の反射は 0（点光源とスポットの反射は残る）。反射の色とリムの色は 1 を超えてもよいが、インスペクターの色の欄は 0〜1 に収めるので、1 を超える色はコードで入れる

```cpp
Engine::Model model = assets.LoadModel("Models/Player/Player.obj", m_litShader);
if (Engine::Material* cape = model.FindMaterial("Cape")) {
    cape->SetDoubleSided(true); // 裏も描く
}
if (Engine::Material* leaves = model.FindMaterial("Leaves")) {
    leaves->SetAlphaMode(Engine::AlphaMode::Cutout); // テクスチャのアルファ × 基本色の A が 0.5 より小さい画素を描かない
}
if (Engine::Material* glass = model.FindMaterial("Glass")) {
    Engine::Vector4 color = glass->GetBaseColor();
    color.w = 0.4f; // A を 1 より小さくすると、モードによらず混ぜて描く（0 以下なら描かない）
    glass->SetBaseColor(color);
}
// テクスチャに透ける画素がある材質は、LoadModel が Engine::AlphaMode::Blend にする（A が 1 でも、テクスチャのアルファで混ぜて描く）
if (Engine::Material* body = model.FindMaterial("Body")) {
    body->SetAlphaMode(Engine::AlphaMode::Opaque); // 島の外だけが透明な画像で Blend になった材質を、混ぜずに描く（深度を書く）
}
// 光る材質（Lit でも Toon でも効く。「発光」の項目）。ブルームが on のカメラで、周りがにじむ
if (Engine::Material* lamp = model.FindMaterial("Lamp")) {
    lamp->SetEmissionStrength(2.0f);                             // 材質の色 × 2 を、光と影の後の色に足す（既定 0 で光らない）
    lamp->SetEmissionMask(Engine::EmissionMask::BaseColorAlpha); // 基本色のテクスチャのアルファの大きい所（模様）だけを光らせる（既定 None は全体）
    lamp->SetAlphaMode(Engine::AlphaMode::Opaque);               // マスクに使うアルファを、透明度に使わない（基本色の A も 1 のまま）
}
// 段の付いた反射とリム（Lit でも Toon でも効く。「反射」と「リム」の項目）
if (Engine::Material* hair = model.FindMaterial("Hair")) {
    hair->SetSpecularEnabled(true);                            // 段の付いた反射を足す（既定 false）
    hair->SetSpecularColor(Engine::Vector3(1.0f, 1.0f, 1.0f)); // 反射の色 × 光の色を足す（PMX は材質の反射色が入る）
    hair->SetSpecularPower(40.0f);                             // 大きいほど光る所が小さい（PMX は材質の反射の強さが入る）
    hair->SetRimEnabled(true);                                 // 視線と平行に近い縁を光らせる（既定 false）
    hair->SetRimPower(3.0f);                                   // 大きいほど縁が細い
}

// Toon のシェーダーで読み、トゥーン、スフィア、輪郭線を Game のコードで入れる（.mtl には語が無い。m_toonShader は、DemoScene と同じく
// GameMain が GetRenderSystem().GetStandardShader(Engine::StandardShader::Toon) で取って渡す）
Engine::Model ball = assets.LoadModel("Models/ToonBall/ToonBall.obj", m_toonShader);
if (Engine::Material* body = ball.FindMaterial("Body")) {
    body->SetToonTexture(assets.LoadTexture("Textures/ToonRamp.png"));    // 縦のランプ（上が光の側、下が影の側）。無ければ陰を付けない
    body->SetSphereTexture(assets.LoadTexture("Textures/SphereRim.png")); // ビュー空間の法線で読む（真ん中が正面、縁が輪郭の向き）
    body->SetSphereMode(Engine::SphereMode::Add);                         // 足す（掛けるなら Engine::SphereMode::Multiply）
    body->SetOutlineEnabled(true);                                        // 輪郭線（法線の向きに押し出した殻）を描く。Lit の Material にも効く
    body->SetOutlineColor(Engine::Vector4(0.05f, 0.04f, 0.04f, 1.0f));    // A が 1 未満なら後ろの色と混ぜ、0 以下なら描かない
    body->SetOutlineSize(1.5f);                                           // 1 で、近くでは 4.6 mm、遠くでも 2 px
    body->SetOutlineAveragedNormalsEnabled(true);                         // 既定と同じ。法線の分かれる所でも殻を割らない（false で頂点の法線で押す。MMD と同じ）
}
```

- インスペクター（Debug 構成）: MeshRenderer の見出しに、Material ごとの「アルファ」（基本色の A。0〜1。色の欄は A を変えない）、「両面」、「アルファの使い方」（`Opaque`、`Cutout`、`Blend`）、「切り抜きの境目」（`Cutout` のときだけ）の欄がある。色、両面、境目、切り抜き（`Opaque` と `Cutout` の切り替え）は直したフレームの描画から効く。描くかと、どのパスで描くか（アルファと `Blend` で決まる）は、次のフレームの描画から変わる（次に要求を積むときに決めるため）。混ぜて描く Material には「透明のパスで描く」が出て、Material が 2 つ以上なら、番号を選ぶ欄の項目に「（半透明）」が付く。テクスチャの行には、透ける画素があれば「（透ける画素あり）」が付く（`LoadModel` が `Blend` にした理由が分かる）。動作確認の DemoScene の格子の箱（`LatticeCube`）で、片面にすると奥の面が消え、`Opaque` にすると穴がふさがることを、ガラスの箱（`RedGlass`、`BlueGlass`）で、アルファを 1 にすると混ぜずに描くことを試せる。トゥーンのテクスチャのある Material には「トゥーン: 16 x 64」のような大きさの行が、スフィアのテクスチャのある Material には「スフィア: 128 x 128」のような大きさの行と「スフィアの使い方」（`None`、`Multiply`、`Add`）の欄が出る（どれも、テクスチャの無い Material には出ない。スフィアの使い方は、直したフレームの描画から効く）。どの Material にも「輪郭線」の欄があり、輪郭線のときだけ「輪郭線の色」（RGB。A は変えない）と「輪郭線の太さ」（0〜10）と「輪郭線に平均した法線」の欄が出る（どれも、直したフレームの描画から効く）。輪郭線にした混ぜて描く Material には「輪郭線は描かない（混ぜて描く材質）」が出る。DemoScene の Toon の球（`ToonBall`、`ToonBallSoft`）で、スフィアの使い方と、輪郭線の色と太さを替えて試せる。どの Material にも「発光の強さ」（0〜10）の欄があり、基本色のテクスチャのある Material には「発光のマスク」（`None`、`BaseColorAlpha`）の欄も出る（どちらも、直したフレームの描画から効く）。どの Material にも「反射」と「リム」の欄があり、反射のときだけ「反射の色」（RGB。0〜1）、「反射の強さ」（0〜200）、「反射のやわらかさ」（0〜1）の欄が、リムのときだけ「リムの色」（RGB。0〜1）、「リムの鋭さ」（0.1〜16）、「リムのやわらかさ」（0〜1）の欄が出る（どれも、直したフレームの描画から効く）。マスクが `BaseColorAlpha` で、`Cutout` か混ぜて描く Material には「テクスチャのアルファは透明度にも使われる」が出る
- 簡易にしているところ: 裏の面も頂点の法線のまま陰を付ける（裏の法線を逆にしない）ので、1 枚の板の裏は、表と同じ明るさになる。切り抜きは、テクスチャ × 基本色のアルファで比べるので、`Cutout` の Material の A を下げると、捨てる画素も増える。ミップの遠い段では、アルファが平均されるので、格子が細ったり太ったりする。MSAA が無い（1 サンプル）ので、切り抜きの縁はなめらかにならない（アルファ・トゥ・カバレッジは使わない。カメラの FXAA を on にすると和らぐ。「ポストエフェクト」の節）。混ぜて描く物の前後は、物の原点とカメラの距離だけで決める（Mesh の境界の箱は、選んだ物へ寄るときにだけ使う）ので、大きな物や交わる物は、前後が崩れることがある。1 つのサブメッシュの中の三角形はファイルの順に描くので、両面で混ぜて描く物は、裏と表の順が崩れることがある。混ぜて描く物は深度を書かないので、1 つの物を全体で半透明にすると（体全体の A を下げるなど）、物の中の前後が崩れる。不透明の物を全部描いてから混ぜて描く物を描くので、同じ位置にある「混ぜて描く材質の後の、不透明の材質」（MMD のモデルのスカートの裏地など）は、MMD と重なり方が逆になる（MMD では後の裏地が上に描かれるが、ここでは模様が裏地の上に見える）。A が 1 より少しだけ小さい材質（0.98 など）も、混ぜて描き、深度を書かない（OBJ と Game が作った Material。PMX の材質は、A が 0.98 以上 1 未満なら、読むときに 1 にして不透明で描く（Warn））。テクスチャの透ける画素は、画像全体で調べる（UV で使う所だけを見ない）ので、島の外だけが透明な画像の材質も、`LoadModel` は `Engine::AlphaMode::Blend` にする。透けるかどうかは、アルファが 255 かどうかだけで決める（254 の画素が 1 つでもあれば、混ぜて描く）。混ぜ方は乗算済みでないアルファだけなので、ミップの遠い段では、縁にアルファ 0 の画素の色が混ざる。色を書く Component（DemoScene の `TriggerGate` の TriggerIndicator など）が持つ Material は、アルファの欄で下げても、その Component が色を書いたときに A が戻る
- 簡易にしているところ（Toon）: Toon の式は、MMD の式から環境色を除いたもの（スペキュラは、段の付いた反射として印で足せる。既定 off。「反射」の項目）。環境色を使わず、光の色はフレームの値（LightComponent の色。既定 1）なので、明るさが MMD と違うことがある（環境色が拡散色の 0.4 倍より小さい材質は明るく、大きい材質は暗く出る。拡散色 1、環境色 0.5 の材質は、どちらも 1 になり同じ）。Toon は場面の環境光を使わない。トゥーンの無い Toon の Material は平らに見える（MMD と同じ）。トゥーンは u = 0 の列を、ミップの 0 段だけで読む。スフィアのサブテクスチャ（MMD のスフィアのモード 3）は無い（PMX のモード 3 の材質は、スフィアを使わない）。MMD の共有トゥーン（toon01〜10）は、`.pmx` の隣の `toonNN.bmp` だけを使う（「モデル（PMX）」の節）。環境色は PMX から読まない（反射色と反射の強さは、反射の印が off のまま Material に入る）。影は、Lit と同じ平行光源の影を受け、影の所がトゥーンの暗い端の色になる（MMD のセルフ影の見え方。トゥーンの無い Toon の Material には、トゥーンの陰としての影は見えない（反射の印が on なら、影の中で平行光源の反射が消えるので、その反射の当たる所だけ影が分かる）。使い方は「影」の節）。MMD の地面影（モデルを平らに潰して床に落とす影）は無い
- 簡易にしているところ（輪郭線）: 太さの 2 つの値（4.6 mm と 2 px）は固定で、メートルで作った人の大きさのモデルに合わせてある（とても大きい物や小さい物では、最小のピクセル数が効くことが多くなる）。頂点ごとの輪郭線の倍率は、PMX の頂点のエッジ倍率だけを使う（OBJ は全部 1 で、顔の内側などの細い線も、材質の太さのまま出る）。輪郭線は、なめらかな法線の閉じた形を前提にする（面ごとの法線の形（立方体など）は、頂点の法線で押すと角で殻が割れて線が切れる。平均した法線の印（`Material::SetOutlineAveragedNormalsEnabled`）が既定の on なので割れないが、3 つ以上の向きがばらばらな束では殻が少しずれ、束ねるのは 1e-5 以内の位置の頂点だけ（それより離れた割れは残る）。開いた形（1 枚の板、片面の布）を裏から見ると、殻の裏が輪郭線の色で見える）。輪郭線はテクスチャを見ないので、`Cutout` の Material に輪郭線を付けると、穴の向こうに殻の裏の色が見えることがある。混ぜて描く Material には輪郭線を描かないので、フェード中（A が 1 未満）の物は輪郭線が消える。輪郭線は混ぜて描く物より先に描く（MMD は全部の材質の後）ので、混ぜて描く面が輪郭線に重なる所だけ、MMD と重なり方が違う。MSAA が無いので、1 px の輪郭線は斜めでぎざぎざになる（カメラの FXAA を on にすると和らぐが、線は少しぼける。「ポストエフェクト」の節）
- 簡易にしているところ（発光）: 発光の色は材質の色（基本色 × 基本色のテクスチャの色）だけで、別の色は持たない（白い所を青く光らせるには、基本色を青にする）。マスクは基本色のテクスチャのアルファだけで、別のマスクのテクスチャは無い。`.mtl` の `Ke`（発光の色）と PMX には使える欄が無いので、`LoadModel` は発光を設定しない（Game のコードで `FindMaterial` から入れる）。発光は周りを照らさない（光源ではない。にじみはブルームの見え方だけ）。にじむのはブルームが on のカメラだけで、off のカメラでは明るくなるだけ。マスクの材質を A でフェードすると、光らない所（アルファ 0）も透ける（テクスチャのアルファが透明度にも効くため）
- 簡易にしているところ（反射とリム）: 反射は平行光源と点光源とスポットごとに、リムは平行光源だけで光り、場面の環境光では光らない。段の定数（反射 0.17〜0.18 と 0〜0.64、リム 0.4 と 0.2〜0.7）は固定で、反射の光る所の広さは強さで決める。リムは、縁の出る向きを変えるずらしを持たず、深度を比べる画面のリムでもないので、平らな面（箱の形の物）では、縁に沿った細い線にならず、視線が面と平行に近い所ほど光る（視線は画素ごとに求めるので、箱の形の髪のような小さな面はほぼ面ごとに光るか光らないが、床のような大きな面は遠くの帯だけが光り、やわらかさ 0 では光る所の境目の線が面を横切る）。材質モーフは反射とリムを動かさない。環境色は無い（「簡易にしているところ（Toon）」）。反射は、裏の面の法線を逆にしない（陰と同じ）が、リムは |N·V| で、裏の面も表と同じに光る。`.mtl` の `Ks` と `Ns` は読まない（OBJ の `LoadModel` の Material は、反射も既定の値のまま）

## 基本形状

コードで作る形の Mesh（`Engine/Graphics/MeshPrimitives.h`）。ファイルを読まずに、立方体、球、カプセル、円柱、平面、トーラスを作る。作るには GraphicsDevice が要るので、Scene の中では作れない（EngineServices に GraphicsDevice は無い）。GameMain の `OnInitialize` で `GetGraphicsDevice()` を渡して作り、Scene に渡す（動作確認の DemoScene では、GameMain が `DemoScene::TryCreateMeshes` を呼んで作る）。

| 関数 | 形 | 引数（既定） | 頂点 / 三角形（既定） |
|---|---|---|---|
| `CreateCubeMesh` | 立方体（面ごとに 4 頂点と法線） | 1 辺 `size`（1） | 24 / 12 |
| `CreateSphereMesh` | UV 球 | 半径 `radius`（0.5）、`segments`（32） | 559 / 960 |
| `CreateCapsuleMesh` | カプセル（ローカルの Y 軸の向き） | 半径 `radius`（0.5）、両端の半球を含む高さ `height`（2）、`segments`（32） | 592 / 1024 |
| `CreateCylinderMesh` | 円柱（ローカルの Y 軸の向き） | 半径 `radius`（0.5）、高さ `height`（2）、`segments`（32） | 132 / 128 |
| `CreatePlaneMesh` | 正方形の平面（y = 0 で +Y を向く。片面） | 1 辺 `size`（1） | 4 / 2 |
| `CreateTorusMesh` | トーラス（輪は XZ 平面、穴は Y 軸） | 輪の半径 `majorRadius`（0.5）、管の半径 `minorRadius`（0.2）、`segments`（32） | 1089 / 2048 |

```cpp
// GameMain の OnInitialize の中で作り、Scene に渡す
Engine::GraphicsDevice& device = application.GetGraphicsDevice();
std::shared_ptr<Engine::Mesh> capsuleMesh = Engine::CreateCapsuleMesh(device, 0.3f, 1.2f); // 失敗したら nullptr（値の誤りは Error を出す）
std::shared_ptr<Engine::Mesh> groundMesh = Engine::CreatePlaneMesh(device);                // 長方形にするときは、Transform の大きさで伸ばす

// Scene の OnLoad の中（m_capsuleMesh は GameMain から受け取った Mesh、m_litShader は Lit のシェーダー）
Engine::GameObject& capsule = CreateObject("Capsule");
Engine::MeshRenderer& renderer = capsule.AddComponent<Engine::MeshRenderer>();
renderer.SetMesh(m_capsuleMesh);
renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.6f, 0.62f, 0.66f, 1.0f)));
capsule.AddComponent<Engine::Collider>().SetCapsule(0.3f, 1.2f); // Mesh と同じ数にすると、Collider の線（Debug 構成の F1）と面が重なる
```

- 数の意味: 半径と高さは Collider（`SetSphere`、`SetCapsule`）と同じ。カプセルの高さは両端の半球を含み、半径の 2 倍以下なら球と同じ形になる（Collider と同じ）。円柱とカプセルの中心は、高さの真ん中
- 細かさ: `segments` は円周を分ける数（3〜1024。既定 32）。球の緯度はその半分、カプセルの半球は 4 分の 1、トーラスの管の周りは同じ数に分ける
- 向きと UV: 外から見て時計回りが表（ほかの Mesh と同じ）。UV は左上が (0, 0) で、外から見て u が右へ、v が下へ増える（立方体の面と同じ。鏡に映らない）。球、カプセル、円柱の側面は、テクスチャ 1 枚を Y 軸の周りに 1 周貼り、継ぎ目（u = 0 と 1）は +Z の側にある（DemoScene の、読み込んだときのカメラから見て奥）。トーラスは、輪の周りに u、管の周りに v を貼る（v の継ぎ目は穴の側）。円柱の蓋と平面は、立方体の上と下の面と同じ向きに、平らに貼る
- 極: 球とカプセルの上下の極では、テクスチャの上の行と下の行が 1 点に集まって縮む（UV 球の性質）
- 輪郭線: 頂点ごとの輪郭線の倍率は持たない（全部の頂点が 1。OBJ と同じ）。球、カプセル、トーラスは法線がなめらかにつながるので、輪郭線が割れない。円柱は蓋と側面で法線が分かれるが、Material の平均した法線の印（`Material::SetOutlineAveragedNormalsEnabled`）が既定の on なので、立方体も円柱も割れない。印を off にすると、蓋の縁と立方体の角で輪郭線の殻が割れ、見る向きによっては線が欠ける（円柱は、側面の殻全体が 45 度の向きに押し出される。「Material の描き方」の節の「輪郭線」）
- 平面は片面: 下からは見えない。両面にするなら `Material::SetDoubleSided(true)`
- 頂点を受け取る口: `TryBuild<形>Geometry`（`TryBuildSphereGeometry` など。引数は Create と同じで、device は要らない）は、頂点とインデックス（`Engine::MeshGeometry`）を返す。`Create<形>Mesh` は、これを Mesh にするだけ
- 値の誤り: 大きさ・半径・高さが 0 以下か有限でない（カプセルの高さだけは 0 も受ける）、`segments` が 3〜1024 の外、トーラスの管の半径が輪の半径以上のときは、Error を 1 行出して、`TryBuild` は `std::nullopt` を、`Create` は nullptr を返す
- 動作確認の DemoScene: 真ん中の下の傾いたカプセル（`TiltedCapsule`）に、Collider と同じ半径と高さのカプセルの Mesh を付けた（Debug 構成の F1 の線が、面に沿って重なる）。影の地面（`ShadowGround`）は、1 辺 1 の平面を Transform の大きさで伸ばした物。人形と右の床の間の地面に、形の見本の球（`SampleSphere`。Checker.png）、円柱（`SampleCylinder`。Toon と輪郭線。輪郭線を平均した法線で押し出すので、蓋の縁でも殻が割れない。インスペクターで「輪郭線に平均した法線」を off にすると、蓋の縁で割れる）、トーラス（`SampleTorus`。Checker.png。ゆっくり回る）を並べた
- 簡易にしているところ: 分割の数は 1 つだけ（球の緯度だけを細かくする、のような分け方はできない）。円錐、ジオ球、正多面体は無い。UV は 1 周に 1 枚を貼るだけで、繰り返しの倍率は無い

## 物理の問い合わせ

Collider の形に、レイを当てる（`Engine::TryRaycast`）か、形を重ねる（`Engine::OverlapSphere` / `OverlapBox` / `OverlapCapsule`）問い合わせ。`Engine/Scene/Physics/PhysicsQuery.h` を include して、Scene か Component から使う（Debug と Release のどちらでも動く）。当たる相手は、物理が当たりを調べる相手と同じ（OnStart が済んで動いていて、破棄や取り除きの予約が無い Collider。静的な物も含む）。レイの型 `Engine::Ray`（`Engine/Utility/Math/Ray.h`）は、始点と長さ 1 の向きを持つ（向きは作るときに長さ 1 にするので、距離はいつもワールドの長さ）。

```cpp
// Component の Update の中。足元の地面を調べる（自分と、自分の子の Collider は除く）
Engine::PhysicsQueryFilter filter;
filter.m_excluded = GetGameObject().GetHandle(); // この GameObject と、その子孫の Collider は調べない
const Engine::Ray down(GetGameObject().GetTransform().GetWorldPosition(), -Engine::Vector3::Up()); // 向きは長さ 1 でなくてよい
if (const std::optional<Engine::RaycastHit> hit = Engine::TryRaycast(GetScene(), down, 2.0f, filter)) { // 2 m まで（省くと上限なし）
    // hit->m_point（当たった点）、hit->m_normal（面の外向きの法線）、hit->m_distance（始点からの距離）
    // hit->m_collider はそのフレームの中だけ使える。覚えるなら hit->m_gameObject（GameObjectHandle）
}

// 画面の点（マウス）からのレイ。カメラの行列は CameraComponent::BuildView で作る（縦横比は窓の幅 / 高さ）
const Engine::Window& window = GetServices().GetWindow();
const Engine::Vector2 screenSize(static_cast<float>(window.GetClientWidth()), static_cast<float>(window.GetClientHeight()));
const Engine::RenderView view = camera.BuildView(screenSize.x / screenSize.y);
if (const std::optional<Engine::Ray> ray = Engine::Ray::TryFromScreenPoint(GetInput().GetMousePosition(), screenSize, view.m_view, view.m_projection)) {
    // 始点は近い面の点。窓の大きさが 0 のときや、逆行列が無いときは nullopt
}

// 重なり（球の中の Collider。Trigger も含める）
filter.m_shouldHitTriggers = true;
for (const Engine::Collider* collider : Engine::OverlapSphere(GetScene(), center, 1.0f, filter)) {
    // そのフレームの中だけ使える。覚えるなら collider->GetGameObject().GetHandle()
}
```

- 絞り込み（`Engine::PhysicsQueryFilter`）: `m_shouldHitTriggers`（既定 false。Trigger の Collider にも当てるか。地面や視線を調べるときに、領域の印で止まらないように）、`m_excluded`（この GameObject と、その子孫の Collider を除く。空なら除かない。キャラクター全体を除くなら根を渡す）
- 箱の引数は、中心、向き、中心から各面までの距離（半分の大きさ）。カプセルは線分の両端と半径（`CollisionShape::FromBox` / `FromCapsule` と同じ。`Collider::SetBox` の全体の大きさや `SetCapsule` の高さとは違う）
- 当たる相手の時点: 問い合わせは、呼んだときの Transform から形を作る。`Update` の中で呼ぶと、そのフレームの物理の結果より新しい位置（先に回った Update が動かした分）で調べる。固定ステップが 0 回のフレームでは、前の物理の結果のまま。そのフレームに付けた Collider は区切りまで登録簿に無く、OnStart（次のフレーム）の前は当たらない（`IGame::OnUpdate` は OnStart の前、Debug のシーンの窓は区切りの後）。`FixedUpdate` の中では、その固定ステップの積分の前の位置（前の固定ステップの押し戻しの後）、`OnCollision*` / `OnTrigger*` の中では、押し戻しを書き戻した後の位置（渡される接触の情報は、押し戻す前に調べたもの）で調べる。調べる相手は、どこで呼んでも物理と同じ
- 始点が形の中にある形には当てない（Unity と同じ）。面の上の始点は、中へ向かえば距離 0 で当たり、外へ向かえば当たらない。押し戻しの後に残るめり込み（`PhysicsSystem::SetAllowedPenetration`。既定 5 mm）のため、物の底の面から下へ撃つと、床の中から始まって床に当たらない。中心から撃ち、`m_excluded` に自分を渡す。中にいるかは Overlap で調べられる
- 返すのは最も近い 1 つだけ（同じ距離なら登録簿で先の物）。Overlap は登録簿の順で、接しているだけ（めり込みが 0）は重ならない（`TryGetContact` と同じ）
- 誤った値: 負か NaN の距離、0 以下の半径、0 以下の半分の大きさ、0 の回転は、アサート（Error のログ）で空。Release では黙って空。+inf の距離は上限なし。向きが 0 のレイは作るときにアサートし、問い合わせでは空
- 動作確認の DemoScene では、MainCamera の `MouseRayProbe`（`Source/Game/Components/`。Game の Component）が、毎フレームの LateUpdate でマウスの下へレイを打つ（100 m まで）。Debug 構成では、当たった点の小さな球と法線の線（当たらなければ 20 m 先の終点の印）を、マウスの下にデバッグの線で描き（F1 で消す・出す）、インスペクターの「Trigger にも当てる」で、真ん中の回る親の立方体（Trigger の球）にも当てられる。Release では問い合わせるだけで、絵は変わらない
- 簡易にしているところ: 当たった物を全部返す形（RaycastAll）、掃いた球（SphereCast）、レイヤーの印は無い。当たるのは Collider の形だけで、Mesh の三角形には当たらない（Collider の無い形の見本や地面は素通りする）。空間を分ける仕組みは無く、全部の Collider を回す（囲む球で先に外す）。形の中から撃ったレイは、その形を無視する（壁の中から始めると壁を抜ける）

## カメラの操作

カメラ（`Engine::CameraComponent` を付けた GameObject）に、Engine の標準の Component `Engine::SceneViewCameraController`（`Engine/Scene/Components/SceneViewCameraController.h`）を付けると、Unity の SceneView のように、マウスとキーボードでカメラを動かせる。遠くの小さな物を、その物の Transform を変えずに近くで見るための物で、Debug と Release のどちらでも動く（インスペクターで選んだ物へ F と階層のダブルクリックで寄るのは Debug 構成だけ）。動作確認の DemoScene では、MainCamera に付けてある（最初の注視点は、原点の回る親の立方体）。

```cpp
// Scene の OnLoad の中
const Engine::Vector3 cameraPosition(0.0f, 2.5f, -5.0f);
Engine::GameObject& camera = CreateObject("MainCamera");
camera.GetTransform().SetLocalPosition(cameraPosition);
camera.GetTransform().LookAt(Engine::Vector3::Zero()); // 原点を見る
camera.AddComponent<Engine::CameraComponent>();
// 注視点（回り込みとホイールの寄りの中心）を、見ている原点にする（注視点の距離の既定は 5 m）
camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance(cameraPosition.Length());
```

| 操作 | 振る舞い |
|---|---|
| 右ドラッグ | 見回す。左右はワールドの上の軸、上下はカメラの右の軸の周りに回す（1 ピクセルで 0.003 rad。約 0.17 度）。カメラの位置で回り、注視点はカメラの前で振れる（距離は保つ） |
| 右ボタン + W / S / A / D | 前 / 後ろ / 左 / 右に進む（移動の速さ。既定は 3 m/s。斜めでも同じ速さ）。注視点も一緒に動く |
| 右ボタン + Q / E | 下 / 上に進む（カメラの上の向き） |
| 右ボタン + Shift | 進む速さを 5 倍にする（速くする倍率） |
| 右ボタン + ホイール | 移動の速さを変える。奥へ回すと 1 ノッチで 1.2 倍に速くし、手前へ回すと 1/1.2 倍に遅くする（0.01〜100 m/s）。カメラは寄らない |
| ホイール | 注視点へ寄る・離れる。奥へ回すと 1 ノッチで距離を 0.9 倍にして寄り（ホイールの寄りの割合 0.1）、手前へ回すと 1/0.9 倍にして離れる。注視点は動かさず、注視点の手前 0.05 m で止まる（注視点を越えて前へ進むのは、右ボタン + W） |
| 中ドラッグ（Alt + 中ドラッグも） | 平行移動する。注視点の深さの点がカーソルに付いてくる。Shift で 4 倍。注視点も一緒に動く |
| Alt + 左ドラッグ | 注視点の周りを回る（感度は見回しと同じ。距離は保つ） |
| Alt + 右ドラッグ | 寄る・離れる。右か下へ動かすと寄り、左か上へ動かすと離れる（縦と横の動きの大きい方の向きで決まるので、斜めに動かしても打ち消し合わない。1 ピクセルで距離の 0.3%）。注視点の手前 0.05 m で止まる |
| F（Debug 構成） | インスペクターで選んでいる物へ寄る。向きは変えず、物の大きさの球が画面に収まる所へすぐ移る。注視点は物の中心になる（この節の「選んだ物へ寄る」） |
| 階層の項目のダブルクリック（Debug 構成） | その物を選び、F と同じく寄る（木の開閉は矢印だけ） |

- 注視点: カメラの前の、注視点の距離（`SetPivotDistance`。既定は 5 m）の所の点。回り込み、ホイール、Alt + 右ドラッグの中心になる。見ている物が注視点になるように、カメラからその物までの距離を `SetPivotDistance` で置く
- 書くのは操作したフレームだけ: 操作の無いフレームは、カメラの Transform に何も書かない（Game のコードとインスペクターで置いた位置と向きは、そのまま残る）。動かすのは LateUpdate で、操作したフレームだけ、Game が Update で書いた値を上書きする。位置と向きはワールドの値で書くので、親の下のカメラにも付けられる
- 向き: 見回しと回り込みは、今の前の向きから左右（yaw）と上下（pitch）を出し直して回す。そのため、回した後は roll（前の軸の周りの傾き）が 0 になり（インスペクターで roll を入れても、次に見回すと 0 に戻る）、上下は ±89 度で止まる（真上と真下は越えない。±89 度の外を向いたカメラは、最初に見回したときに ±89 度へ跳ぶ）。平行移動、飛ぶ、寄るは位置だけを変えるので、roll は残る
- ドラッグの決まり: ドラッグの型は、ボタンを押したフレームに決まり、そのボタンを離すまで変わらない（途中で Alt を離しても回り込みは続く。ドラッグの間に押したほかのボタンは使わない）。押したフレームのマウスの動きは使わない
- 選んだ物へ寄る（Debug 構成）: 階層で物を選んで F を押す（ImGui の入力欄を使っている間は効かない）か、階層でその物をダブルクリックすると、カメラの向きを変えずに、その物を囲む球が画面に収まる所へすぐ移る（選んだ物の Transform は変わらない）。注視点は球の中心になるので、続けて Alt + 左ドラッグで物の周りを回り、ホイールで寄れる。カメラが動くのは次のフレームの絵から。カメラ自身（DemoScene の MainCamera）を選んでいるときは何もしない
  - 物の大きさ（球）は、次の順で最初に見つかったものから決める: 物と子孫の、動いている MeshRenderer の Mesh の境界の箱をワールドで合わせた箱を囲む球（中心は箱の中心、半径は対角線の長さの半分。空の親を選ぶと、子を全部収める。止まっている物の MeshRenderer は入れない）→ 物の Collider の形を囲む球（Mesh の無い、Collider だけの物）→ 物のワールドの位置を中心に、ワールドの大きさの最大 × 0.5 を半径にした球。半径は 0.01 m 以上にする。Mesh の境界の箱は休みの姿勢の頂点の値なので、骨とモーフで動く物（PMX の人形など）は少しずれる
  - 距離は 半径 ÷ sin(縦と横の画角の小さい方の半分)（縦の画角 60 度の横長の窓なら、半径の 2 倍）。手前が近い面で切れないように、半径 + 近い面 × 2（既定の近い面 0.1 m なら、半径 + 0.2 m）より近づかない。そのため、小さな物（縦の画角 60 度の横長の窓と既定の近い面では、半径が 0.2 m より小さな物）は、画面に小さめに出る（もっと大きく見るには、`CameraComponent::SetClipPlanes` で近い面を下げる）
  - 寄るのは、Scene の中で動いている最初の `SceneViewCameraController`（同じ Scene に 2 つ以上付けたときは、F に使わない方を無効にする）。付けていなければ何もしない。Game のコードからは、Release でも `Frame(gameObject)`（物へ寄る）と `FrameSphere(center, radius)`（球へ寄る）を呼べる（`Engine::SceneViewCameraController::FindActive(scene)` で、動いている最初のものを引ける。無ければ nullptr）
- ImGui とのかかわり（Debug 構成）
  - ImGui の窓（階層、インスペクターなど）の上で押したドラッグと、窓の上で回したホイールは、カメラに届かない（窓のスクロールなどに使われる）。シーンで押したドラッグは、ImGui の窓の上を通っても続く
  - ImGui のメニュー（見出しの右クリックの「コードとしてコピー」など）が開いている間にシーンで押したドラッグは、メニューを閉じるだけで、カメラは動かない（もう一度押す）
  - ImGui の入力欄（数の欄をダブルクリックして打つ所など）を使っている間は、キー（W、Shift、F など）が効かない（見回しは効く）。シーンを左クリックすると入力欄が外れ、その後は効く。入力欄を使ったまま Alt + 左ドラッグを始めると、入力欄が外れた次のフレームから回り込む
  - シーンの窓のギズモ（「ギズモ（Debug）」の節）の取っ手の上でも、右ドラッグ、中ドラッグ、ホイールは効く。取っ手の上の Alt + 左ドラッグは回り込みになる（ギズモは掴まない）。ギズモで掴んでいる間は、マウスがカメラに届かない。右ボタンを押している間の W / E は飛ぶ操作で、ギズモの切り替え（W / E / R）は効かない
- 日本語入力: 日本語入力をオフにして使う（オンだと、キーが IME の印（VK_PROCESSKEY）で届くので、右ボタン + W / S / A / D / Q / E が効かない）
- フォーカスと窓の外: ドラッグの途中でほかの窓へ移る（Alt + Tab など）か、窓の外でボタンを離すと、ドラッグは終わる。右ドラッグでカーソルが画面の端に着くと、見回しもそこで止まる（ボタンを離して持ち直す）
- 時間: 飛ぶ速さには、LateUpdate の deltaTime（Time の倍率を掛けた値）を使う。見回し、平行移動、寄るは、マウスの動きとホイールの量だけで決まる
- ほかの操作と一緒に使うとき: 追従などのほかのカメラの操作と一緒に付けるときは、片方を無効にする（`SetEnabled(false)`。操作したフレームは、後に動いた方が勝つ）。Game のキー（WASD で動く主人公など）と右ボタン + W / S / A / D が重なるときは、Game の側で `GetInput().IsMouseDown(Engine::MouseButton::Right)` の間はキーを読まない
- インスペクター（Debug 構成）: `SceneViewCameraController` の見出しに、「移動の速さ」（m/s。0.01〜100）、「速くする倍率」（1〜20）、「見回しの感度」（1 ピクセルあたりの度。0.01〜1）、「ホイールの寄り」（1 ノッチの割合。0.01〜0.5）、「注視点の距離」（m。0.05〜1000。カメラは動かさず、次の操作から、その距離の点を注視点にする）の欄と、操作の 1 行が出る。右ボタン + ホイールで変えた速さと、ホイールで変わった注視点の距離も、ここで見る。「コードとしてコピー」では、`SetMoveSpeed`、`SetFastMultiplier`、`SetLookSensitivity`、`SetZoomStep` の 4 行と、`//` を付けた `SetPivotDistance` の行（その瞬間の値）が出る。カメラの位置と向きは、Transform のコピーで写す（「コードとしてコピー」の節）
- 動作確認の DemoScene: MainCamera に付けている。DemoScene のキーとボタンは「動作確認の DemoScene」の節の表
- 簡易にしているところ: 加速とイージングが無い（いつも同じ速さで進む。速さは右ボタン + ホイールで変える）。画面の端でカーソルが反対側に出ない（見回しが端で止まる）。カーソルを隠さない。矢印キーでは動かない。移動の速さを画面に出さない（Debug 構成のインスペクターで見る）。ホイールの寄りは 1 ノッチで 10% と大きく（Unity は約 1.5〜4.5%）、0.05 m で止まる。Alt + 右ドラッグは注視点を越えず、Shift で速くならない。上下は ±89 度で止まる（Unity は真上を越えて裏返る）。Unity の Alt + ホイール（カーソルの下へ寄る）、中クリックで注視点を決めること、2D と正射影の操作は無い。選んだ物へはすぐ移る（Unity はなめらかに移る）。もう一度 F を押しても、さらには寄らない。選んだ物を追い続ける操作（Unity の Shift + F）と、画面の物をクリックして選ぶことは無い（物は階層で選ぶ）

## ギズモ（Debug）

Debug 構成のシーンの窓で、インスペクターで選んだ物を、画面の取っ手を掴んで動かす・回す・大きさを変える（`Engine::TransformGizmo`。`Engine/DebugTools/TransformGizmo.h`）。変えた値は保存しないので、残すときは「コードとしてコピー」で Scene の `OnLoad` に戻す。

- 切り替え: インスペクターの「コードとしてコピー」の下の 1 行で、「移動 (W)」「回転 (E)」「大きさ (R)」と「ローカルの軸 (X)」を選ぶ。キーの W / E / R と X でも切り替わる（X は大きさのときは効かない。選んだ物があり、ImGui の入力欄を使っておらず、Ctrl・Shift・Alt と右ボタンを押していない間だけ。右ボタン + W / E はカメラの飛ぶ操作のまま）。右ボタンより先に W か E を押してから飛び始めると、ギズモも切り替わる（Unity と同じ）。ドラッグの間は切り替わらない。起動したときは移動・ワールドの軸（保存しない）。キーは Game にも届く（今の DemoScene は、右ボタン無しの W / E / R / X を使わない）
- 取っ手: 選んだ物の位置に、X（赤）・Y（緑）・Z（青）の取っ手を出す。画面の上でいつも同じ大きさ（矢印の長さと輪の半径が 100 px）。カーソルが当たっている取っ手は、黄みの橙になる
  - 移動: 3 本の矢印と、2 軸の間の小さな四角（YZ・ZX・XY の面）
  - 回転: 3 つの輪（その軸の周りに回す）の、カメラに向いた半分（軸が物からカメラへの向きにそろう輪は全周。画面の端の物では、画面で円に見える輪でも外側が欠ける）
  - 大きさ: 3 本の軸の先の丸と、中心の丸（一様）
- 軸の向き: ワールドの軸か、「ローカルの軸」なら物の向き（`Transform::Right` / `Up` / `Forward` と同じ向き。親の回転も入る）。大きさは、いつもローカルの軸（ワールドの大きさを置く口が無いため）
- 動かし方（移動）: 矢印を左ドラッグすると、その軸の向きにだけ動く。四角を左ドラッグすると、その面の上だけで動く。掴んだ所がカーソルの下に残る。離すと止まる。四角が重なって見える所では、上に描いた（手前の）四角を掴む
- 回し方（回転）: 輪を左ドラッグすると、その軸の周りに回る。輪がカメラの方を向いているときは、輪に沿ってなぞると、掴んだ所がカーソルの下に残り、1 周を越えても回り続ける。輪が真横に近い（画面で細い楕円か線に見える）ときは、掴んだ所の輪の向きにまっすぐ動かすと回る（100 px で約 57 度。掴んだ所はカーソルから離れる）。ドラッグの間は、掴んだ輪と、回した角度の扇を出す
- 変え方（大きさ）: 軸の先の丸を左ドラッグすると、その軸の大きさが、中心からの距離が掴んだときの何倍になったかで変わる（先を 2 倍の所へ動かすと 2 倍）。中心の丸を左ドラッグすると、3 つの成分が同じ倍率で変わる（右へ 100 px で 2 倍、左で小さくなる）。倍率は 0.001 より小さくならない（0 にも負にもならない）。0 の成分は 0 のまま。ドラッグの間は、元の長さの灰色の線を残し、倍率の長さの線を出す。Collider の形は大きさと一緒に変わる（ほかの Collider に重なれば押し戻される）
- 刻み: Ctrl を押している間は、掴んだときからの差を、移動は 0.25 m、回転は 15 度、大きさは倍率 0.1 ずつにそろえる。途中で Ctrl を離すと、そろえない値に戻る
- 掴めない所: 移動の矢印の付け根（中心の近く。大きさでは、そこは中心の丸（一様）の取っ手になる）、視線とほぼ平行な矢印と軸と、真横を向いた四角（どれも出さない）、輪の奥の半分（描かない）、ImGui の窓の上（取っ手は窓の下に描く）、カメラの後ろの物、MainCamera 自身。インスペクターの数の欄に打っている間の最初の左は、欄を外すだけで掴まない（もう一度押すと掴む）
- カメラが動くとき: ドラッグの間は、掴んだときのカメラで動きを解く。MainCamera が動かす物の子のときや、物を追うカメラのときも、物は飛ばない（カメラが動いた分だけ、掴んだ所はカーソルの下から離れる）
- カメラの操作とのかかわり: 取っ手の上でも、右ドラッグ（見回し）、中ドラッグ、ホイールは今までどおり効く。Alt + 左ドラッグは回り込みになり、ギズモは掴まない。右か中のボタンを押している間の左では掴まない。掴んでいる間は、マウスがカメラの操作に届かない（F で寄る操作も効かない）
- 動かない所: カーソルを消失点や地平線の近くへ動かしたとき、物がカメラの後ろか遠い面の外へ出る所では、物は止まったまま（見えない所へ飛ばない）。回転では、輪の平面とカーソルのレイが平行に近いフレームは回さない。祖先の大きさが 0 の物は、移動では掴めない（回転と大きさは掴める）
- 変えた値: 移動はワールドの位置を、回転はワールドの回転を書き、大きさはローカルの大きさを書く。離したときに、ローカルの位置を 0.001 m、ローカルの回転を度（pitch、yaw、roll）で 0.01、ローカルの大きさを 0.001 刻みに丸める（インスペクターの欄と同じ桁。回転は、丸めると 0.02 度より変わる所（pitch が ±90 度のごく近く。オイラー角の分け方が変わる所）では丸めない）。インスペクターの欄は、同じフレームで新しい値を出す
- インスペクターの回転の度: 回転が変わったときは、出していた度に最も近い度（同じ回転になる 2 通りのオイラー角と 360 度の倍数から選ぶ。`Engine::ToEulerNearest`。`Engine/Utility/Math/EulerAngles.h`）を出すので、ギズモで回しても (100, 20, 0) が (80, -160, 180) に飛ばず、179 度の次は 181 度になる。回り続ける物（DemoScene の ParentCube）は、度が 360 を越えて増え続ける（100 周を越えたら、-180〜180 度の値に戻る）
- Rigidbody の付いた物: Kinematic でない物は、掴んでいる間は速度を 0 にする（離すと、止まった状態から落ち始める）。ほかの Collider に重なれば押し戻される。Kinematic の物は速度を変えず、押し戻されもしない。動作確認の DemoScene の物を y < -6.5 へ動かすと、投げる立方体は元の位置から投げ直され、積む箱は元の位置から落とし直される
- 毎フレーム位置や向きを書く物: 親が回っている子（DemoScene の ChildCube）は、ワールドの軸で動かしても、離した後は親と一緒に回る。回っている物（ParentCube と ChildCube の Spinner）を回転で掴むと、掴んでいる間は回るのが止まって見え（ギズモが毎フレーム、掴んだときの回転から回した値を書く）、離すと続きから回る。奥の左のマーカー（HopSequence）は、C を押すと、起動したときの位置へ戻って跳ねる
- 回った親の下の大きさ: 取っ手の向きは物のワールドの回転から作るので、回った子の親が軸ごとに違う大きさを持つとき（ゆがみのある変換）は、取っ手の向きと実際に伸びる向きがずれる
- 光: DemoScene の `Sun`（平行光源。位置は原点）を回すと、光と影の向きが変わる。`SpotLight`（スポット）を回すと照らす向きが変わり、`PointLight` と `SpotLight` を動かすと照らす所が動く（「光」の節）
- Release 構成には無い（絵も変わらない）
- 簡易にしているところ: 移動の中心の取っ手（画面の平面で動かす）、画面の平面で回す外の輪、大きさの面（2 軸を同時に変える）の取っ手、刻みの値を変える欄、取り消し、ドラッグの間の値の文字、骨のギズモは無い

## パッド

XInput のパッド（Xbox のパッドと、XInput として見えるパッド）を 4 台まで読める。Component では `GetInput()`、Scene の外（`GameMain`）では `Application::GetInput()` から、キーとマウスと同じ `Engine::Input` で読む。番号（0〜3）は XInput の枠の番号で、ふつう 1 台目は 0。

```cpp
// Component の Update(float deltaTime) の中
const Engine::Input& input = GetInput();
if (input.IsGamepadConnected(0)) {
    const Engine::Vector2 stick = input.GetGamepadLeftStick(0); // 長さ 0〜1。右と上が正
    Engine::Transform& transform = GetTransform();
    transform.SetLocalPosition(transform.GetLocalPosition() + Engine::Vector3(stick.x, 0.0f, stick.y) * (3.0f * deltaTime));
    if (input.IsGamepadButtonPressed(0, Engine::GamepadButton::A)) {
        // ジャンプなど
    }
}
```

- ボタン: `Engine::GamepadButton` の A、B、X、Y、LeftShoulder（LB）、RightShoulder（RB）、Back、Start、LeftStick と RightStick（スティックの押し込み）、DPadUp / DPadDown / DPadLeft / DPadRight（十字キー）。`IsGamepadButtonDown`（押されている）、`IsGamepadButtonPressed`（このフレームで押された）、`IsGamepadButtonReleased`（このフレームで離された）。ガイドボタン（真ん中の Xbox のボタン）は読めない
- スティック: `GetGamepadLeftStick` と `GetGamepadRightStick`。丸い遊びを引き、遊びの外を 0〜1 に伸ばした値（ゆっくり倒すと 0 から増え、端まで倒すと長さ 1。斜めでも 1 を超えない）。y は上が正（マウスの y は下が正なので逆）
- トリガー: `GetGamepadLeftTrigger` と `GetGamepadRightTrigger`。遊びを引いた 0〜1
- 遊び: 既定は XInput の勧める値（スティックは左 7849、右 8689（32767 のうち。約 24% と 27%）、トリガーは 30（255 のうち。約 12%））。`Application::GetInput().SetGamepadDeadZones(...)` で変えられる（`Engine::GamepadDeadZones` の割合。0 以上 1 未満。全部のパッドに効く）。Component の `GetInput()` は読むだけなので、変えるのは `GameMain` から
- つながっていないパッド: `IsGamepadConnected` が false で、ボタンは false、スティックとトリガーは 0。抜くと、押していたボタンは離されたことになる。差し直すと、Windows が機器のつなぎ替えを窓に知らせたフレームから読める（つないでいない枠は、毎フレームは問い合わせない。XInput は、つないでいない枠の問い合わせが遅いため）
- フォーカス: ほかの窓を使っている間は、パッドは何も押していないことになる（押していたボタンは離されたことになり、戻った後も押したままのボタンは、また押されたことになる）。ImGui の入力欄を使っている間（キーが効かない間）も、パッドは効く（FW は ImGui のパッドの操作（`ImGuiConfigFlags_NavEnableGamepad`）を立てないので、ImGui の窓はパッドで動かない。ImGui のデモの窓の設定で立てると、ImGui とゲームの両方にパッドが効く）
- 毎フレームの読み取り: Application が `Window::ProcessMessages` の後に `Input::UpdateGamepads` で読む。Game から呼ぶことは無い
- 「デバッグ」の窓（Debug 構成）: 「パッド」の見出しに、4 つの枠ごとに、つながっているか、押しているボタン、スティック（L、R）とトリガー（LT、RT）の値が出る
- 簡易にしているところ: XInput だけ（PlayStation のパッドなどは、Steam Input などで XInput として見える形にする）。振動、生の値、ボタンとキーの名前づけ（「ジャンプ」をキーとパッドにまとめる形）は無い

## パーティクル

粒（火花、煙など）は、Engine の標準の Component `Engine::ParticleEmitter`（`Engine/Scene/Components/ParticleEmitter.h`）で出す。粒は CPU で動かし、カメラを向く板（ビルボード）にして、Engine の `ParticlePass` が透明の物の後に描く。Debug と Release のどちらでも動く。動作確認の DemoScene では、回る親の立方体の上の奥に、加算の火花（`Sparks`）とアルファの煙（`Smoke`）を置いてある。

```cpp
// Scene の OnLoad の中
Engine::GameObject& sparks = CreateObject("Sparks");
sparks.GetTransform().SetLocalPosition(Engine::Vector3(0.0f, 1.0f, 2.0f));
Engine::ParticleEmitter& emitter = sparks.AddComponent<Engine::ParticleEmitter>();
emitter.SetEmissionRate(60.0f);                                 // 毎秒 60 個
emitter.SetLifetime(0.6f, 1.0f);                                // 寿命の幅（秒）
emitter.SetSpeed(2.0f, 3.0f);                                   // 速さの幅（m/s）
emitter.SetConeAngle(Engine::Math::ToRadians(20.0f));           // 局所の +Y の周りの円錐の半角
emitter.SetAcceleration(Engine::Vector3(0.0f, -9.8f, 0.0f));    // 重力
emitter.SetStartColor(Engine::Vector4(1.0f, 0.3f, 0.0f, 0.8f)); // 色は始めと終わりを線形に混ぜる
emitter.SetEndColor(Engine::Vector4(1.0f, 0.35f, 0.0f, 0.0f));
// 煙のように光らない粒は、アルファで混ぜる
// emitter.SetBlendMode(Engine::ParticleBlendMode::AlphaBlend);
```

| 値 | 意味（既定） |
|---|---|
| `SetEmissionRate` | 毎秒に出す数（20）。端数はためて次のフレームに出す。0 なら `Emit` の分だけ |
| `SetLifetime(min, max)` | 寿命の幅（1〜1.5 秒）。粒ごとに乱数で選ぶ |
| `SetSpeed(min, max)` | 出す速さの幅（1〜2 m/s） |
| `SetConeAngle` | 出す向きの円錐の半角（0.4 rad）。向きは GameObject の局所の +Y の周り。0 でまっすぐ、π で全部の向き |
| `SetSpawnRadius` | 出す所の球の半径（0）。中心は GameObject の位置 |
| `SetAcceleration` | 加速度（ワールドの向き。0） |
| `SetDamping` | 速度の減衰（0。Rigidbody と同じ式） |
| `SetStartSize` / `SetEndSize` | 板の 1 辺の長さの始めと終わり（0.2 → 0.2） |
| `SetStartColor` / `SetEndColor` | 色の始めと終わり（白 → 白の A 0）。RGB は 1 を超えてもよい |
| `SetBlendMode` | `Additive`（加算。既定）か `AlphaBlend`（アルファ） |
| `SetTexture` | 粒のテクスチャ（nullptr なら、中心から縁へ滑らかに薄くなる丸い粒） |
| `SetMaxParticles` | 同時に生きる粒の最大の数（1,000。1〜65,536）。着いたら、それ以上は出さない |
| `SetSeed` | 乱数の種（1）。同じ種と同じ deltaTime の列なら、同じ粒になる |
| `Play` / `Stop` / `Emit(n)` / `Clear` | 出し始める / 出すのをやめる（残りは寿命まで動く）/ n 個をすぐ出す / 全部消す |

- 粒はワールドの空間に置く: 出した後に GameObject を動かしても、出した粒はその場で動き続ける。粒を進めて出すのは LateUpdate（Update で動かした後の位置から出す）。GameObject か Component を無効にすると、粒は全部消える
- 混ぜ方: 加算は、粒の色 × A を後ろの色に足す（重なった所が明るくなる。順によらず同じ絵）。アルファは、乗算済みでないアルファで混ぜ、`ParticlePass` が粒をカメラから遠い順に並べて描く。出す物どうしも、出す物の位置でカメラから遠い順に描く
- 前後: 深度は比べて書かない。不透明の物の奥の粒は隠れる
- インスペクター（Debug 構成）: 「再生中」、「粒の数」、毎秒の数、寿命、速さ、円錐の角（度）、出す所の半径、加速度、減衰、大きさ、色（RGB）とアルファ、混ぜ方の欄が出る。「コードとしてコピー」では、セッターの行（止めていれば `//` を付けた `Stop()`）が出る
- 簡易にしているところ: 透明の物（ガラスなど）の奥の粒も、透明の物の手前に描かれる（粒は透明の物を全部描いた後に描く）。色はガンマのまま計算する。ポストエフェクトが全部 off のカメラは 8 ビットの裏のバッファに描くので、加算の粒は 1 で切れる。どれかが on のカメラは場面の的（16 ビットの浮動小数）に描くので、1 を超えた分も残り、ブルームが on なら閾値（既定 1）を超えた分がにじむ。最後は 8 ビットの画面で 1 に切れる（トーンマップが on なら、肩の曲線で 1 へ近づくように縮める。「ポストエフェクト」の節）。どちらでも、明るい背景の上の加算の粒は白に近くなる。粒は影を落とさず、受けもしない（影の絵に描くのは不透明の物だけで、粒のシェーダーは影の絵を読まない）。色と大きさは始めと終わりの線形だけで、曲線、回転、伸びる板、ほかの出す形（箱、メッシュの面）、ローカルの空間、不透明の物との交わりを薄くすること（柔らかい粒）は無い。インスペクターの色の欄は 0〜1 なので、1 を超える色はコードで入れる。粒どうしの当たりと、ほかの物との当たりは無い

## サウンド

Windows に入っている XAudio2（XAudio2.9。Windows 10 から）で音を鳴らす。外部のライブラリは使わない。読める音は WAV だけ。

- 読み方: `AssetManager::LoadSound("Sounds/Jump.wav")`（Scene と Component からは `GetServices().GetAssetManager()`、GameMain からは `GetAssetManager()`）。パスは Assets からの相対で、ほかの資産と同じく、使われている間は同じ `Engine::SoundClip` を返す。全部をメモリに読む（1 分のステレオ 44.1 kHz 16 ビットで約 10 MB）。読めなければ Error を出して nullptr（nullptr のまま渡してよい。鳴らない）
- 読める WAV: PCM の 8、16、24、32 ビットと、32 ビットの浮動小数（WAVE_FORMAT_EXTENSIBLE で包んだ物も）。モノラルかステレオ。標本の周波数は 1,000〜200,000 Hz。ADPCM、xWMA、MP3 を包んだ WAV、3 チャンネル以上は読まない。OGG と MP3 のファイルも読まないので、Audacity などで WAV に書き出してから使う
- 音の土台: `Engine::AudioSystem`（`Engine/Platform/Audio/AudioSystem.h`）。Application が持ち、Scene と Component からは `GetServices().GetAudioSystem()`、GameMain からは `GetAudioSystem()`（`Engine::Application`）で取る
- 音量: 主の音量（`SetMasterVolume`）と、バス（`Engine::AudioBus::Music`（BGM）と `Effects`（効果音））ごとの音量（`SetBusVolume`）。どれも 0〜1 の倍率で、鳴らす音の音量 × バスの音量 × 主の音量 になる。Debug 構成の「デバッグ」の窓の「音」の見出しで直せる（保存しない）
- GameObject の無い効果音（UI の音など）: `GetAudioSystem().PlayOneShot(clip)`（バス、音量、高さを選べる）。止める口は無く、鳴り終わると声を使い回す。同時に 32 まで（超えると一番古い音を止める）
- 1 つの音を持って鳴らし続ける（シーンをまたぐ BGM など）: `Engine::AudioPlayback`（`Engine/Platform/Audio/AudioPlayback.h`）を Game のサービスが持つ。`Initialize(audioSystem, clip, Engine::AudioBus::Music)`、`SetLooping(true)`、`Play()`。`Stop`、`Pause`、`Resume`、`IsPlaying`、`SetVolume`（0〜1）、`SetPitch`（0.25〜4）もある。`IGame::OnFinalize` までに手放す（残っていると、終わるときに Warn が出る）

```cpp
// GameMain が持つ BGM（Scene を切り替えても鳴り続ける）
m_bgm.Initialize(application.GetAudioSystem(), application.GetAssetManager().LoadSound("Sounds/Title.wav"), Engine::AudioBus::Music);
m_bgm.SetLooping(true);
m_bgm.Play();
// GameMain::OnFinalize で m_bgm.Reset();
```

- 止める、一時停止、鳴っている音の鳴らし直し、鳴っている音の破棄（`AudioSource` を無効にする、破棄する、Scene を下ろすときも）は、音量を 0 に下げてから 30 ms 後（`AudioSystem::kFadeTime`）に行う。波形が途中で切れて、ぷつっと鳴らないようにするため。鳴らし直しの音は、その分だけ遅れて鳴る
- 時間の倍率（`Time::SetTimeScale`）では、音は止まらず、遅くならない（止めるなら `Pause`）。窓が後ろに回っても鳴り続ける
- 音の機器が無い PC では、起動のときに Warn を 1 回出し、音を鳴らさずに動く（鳴らす口は何もしない）。鳴らしている途中で機器が抜けたとき（イヤホンを抜くなど）は、Error を 1 回出して鳴らなくなる（作り直さない。起動し直す）
- ライブラリ（`xaudio2.lib`）は、使う .cpp の `#pragma comment(lib, ...)` でリンクする（`.vcxproj` には書かない）

### AudioSource と AudioListener

Unity と同じ考え方の Component（`Engine/Scene/Components/AudioSource.h`、`AudioListener.h`）。GameObject に付けて鳴らす。

```cpp
// Scene の OnLoad の中
Engine::AssetManager& assets = GetServices().GetAssetManager();
camera.AddComponent<Engine::AudioListener>();                 // 聞き手（MainCamera に 1 つ）

Engine::AudioSource& bgm = CreateObject("BgmPlayer").AddComponent<Engine::AudioSource>();
bgm.SetClip(assets.LoadSound("Sounds/Stage.wav"));           // SetClip と SetBus は AddComponent の後に呼ぶ
bgm.SetBus(Engine::AudioBus::Music);
bgm.SetLooping(true);
bgm.SetPlayOnStart(true);                                     // OnLoad の後の最初のフレームの OnStart で鳴り始める

Engine::AudioSource& engine = car.AddComponent<Engine::AudioSource>();
engine.SetClip(assets.LoadSound("Sounds/Engine.wav"));       // 3D の音はモノラルの WAV にすると、左右がはっきり分かる
engine.SetSpatial(true);                                      // 自分の位置から鳴る（聞き手からの左右と距離で変わる）
engine.SetDistanceRange(1.0f, 30.0f);                         // 1 m までは減らず、そこから 1/距離 で減り、30 m で聞こえなくなる
engine.SetLooping(true);
engine.Play();
// 足音などは、同じ AudioSource から重ねて鳴らす: engine.PlayOneShot(assets.LoadSound("Sounds/Step.wav"), 0.5f);
```

- 口: `Play`（頭から）、`Stop`、`Pause`、`Resume`、`IsPlaying`、`SetVolume`（0〜1）、`SetPitch`（0.25〜4）、`SetLooping`、`SetPlayOnStart`、`SetBus`、`SetSpatial`、`SetDistanceRange`、`PlayOneShot`
- 有効と無効: 無効にする（`SetEnabled(false)`、`GameObject::SetActive(false)`）と止まり、有効に戻すと、`SetPlayOnStart(true)` なら頭から鳴り直す。破棄（Scene を下ろすときも）で止まる
- ループ: `SetLooping(true)` は次の `Play` から効く。鳴っている間に `false` にすると、今の回の終わりで止まる
- 3D: 左右の振りと距離の減りだけ（ドップラーと、音の向きと、壁で遮ることは無い）。ステレオの音も 3D にできる（2 つのチャンネルを出どころに重ねる）。`AudioListener` が無いフレームは、3D の音を 3D にせずに鳴らす（Warn を 1 回）。2 つ以上あると Warn を 1 回出し、後に動いた物を使う
- 動作確認の DemoScene: BgmPlayer が和音の BGM をループで鳴らし、親の周りを回る子の立方体が 3D のうなりを鳴らす（カメラの左右を回るように聞こえる）。Space で短い効果音を鳴らす（音は自作。`Assets/README.md`）
- インスペクター（Debug 構成）: `AudioSource` の見出しに、音の名前と長さ、再生中（on で鳴らし、off で止める）、音量、高さ、ループ、OnStart で鳴らす、バス、3D、近い距離、遠い距離。「コードとしてコピー」で、`SetBus` から `SetDistanceRange` までの行と、音のパスのコメントが出る

## 光

光は、GameObject に `Engine::LightComponent` を付けて置く。種類（`LightComponent::SetType`）は 3 つ。

- 平行光源（`Engine::LightType::Directional`。既定）: 向きだけを持ち（Transform の前（+Z）が光の進む向き）、場所によらず同じ光。環境光の色（`SetAmbientColor`）も持ち、影を落とす（「影」の節）。Scene は、動いている平行光源のうち最初の 1 つを使う
- 点光源（`Engine::LightType::Point`）: Transform の位置から全部の向きへ、届く範囲（`SetRange`。m。0 より大きい有限の値。既定 10）まで光る
- スポット（`Engine::LightType::Spot`）: 位置から前の向きの円錐へ、範囲まで光る。円錐は外側の全角（`SetSpotAngle`。ラジアン。0 より大きく π より小さい。既定 30 度）と内側の全角（`SetSpotInnerAngle`。0 以上 π より小さい。既定 20 度）で決め、内側の中は角度で暗くならず、外側までなめらかに暗くなる（内側が外側より大きければ、外側の所で硬い縁になる）。範囲の外と有限でない値はアサートで止まる

```cpp
// 松明（橙の点光源。影は落とさない）
Engine::GameObject& torch = CreateObject("Torch");
torch.GetTransform().SetLocalPosition(Engine::Vector3(0.0f, 1.5f, 0.0f));
Engine::LightComponent& light = torch.AddComponent<Engine::LightComponent>();
light.SetType(Engine::LightType::Point);
light.SetColor(Engine::Vector3(1.0f, 0.6f, 0.25f));
light.SetIntensity(1.5f);
light.SetRange(4.0f); // 4 m より遠くは照らさない
```

- 色と強さ: `SetColor`（RGB）と `SetIntensity`（色に掛ける）は、どの種類でも使う。環境光の色と影の設定は、平行光源だけが使う
- 点光源とスポットの明るさ: 色 × 強さ × 減衰。減衰は、範囲の窓 saturate(1 − (d / 範囲)⁴)² ÷ (d² + 1)（d は光からの距離（m）。光の中心で 1、1 m で約 0.5、範囲でなめらかに 0）× スポットの角度の減衰（`EngineAssets/Shaders/PunctualLights.hlsli`）
- Lit の物: 光ごとに、基本色 × テクスチャ × 光 × N·L × 減衰 を足す（ランバート）。Toon の物: 光ごとに、光の当たる側（N·L > 0）だけ、saturate(基本色 × 光 × 減衰) × テクスチャ × トゥーン（ランプを v = 0.5 − 0.5 N·L で読む）を足す（陰の段は平行光源と同じランプで付く。スフィアは掛けない）
- 反射とリム: 段の付いた反射（「Material の描き方（両面、切り抜き、半透明）」の「反射」。印が on の Material）は、点光源とスポットごとにも足す（減衰を掛け、影は掛けない）。リムは平行光源の色だけ
- 数と選び方: Scene は、動いている点光源とスポットを 16 個まで使う。17 個以上なら、カメラから光の届く球の表面までの近い順（同じなら先に作った物）に 16 個を選び、超えた最初のフレームに Warn を 1 回出す
- 平行光源の無い場面: 動いている LightComponent があるのに平行光源が無ければ、平行光源の光と環境光を 0 にする（置いた光だけで照らす。夜の場面）。光の届かない所は暗い。加算のスフィア、材質の発光、粒、背景の空は光によらずに見え、空の太陽の円は消える。LightComponent が 1 つも無い場面は、既定の白い平行光源と環境光で照らす
- デバッグの線（Debug 構成で、デバッグの線が on のとき）: 点光源は範囲の球を、スポットは外側の円錐と範囲の球の重なり（円、頂点から円への 4 本、球の帽子の 2 つの弧）を、光の色で描く（平行光源は描かない）
- インスペクター（Debug 構成）: LightComponent の見出しの先頭に「種類」（`Directional`、`Point`、`Spot`。コードの識別子なので訳さない）の欄が出る。点光源とスポットでは「色」「強さ」の後に「範囲」、スポットではさらに「外側の角度」「内側の角度」（度）が出る（環境光と影の欄は平行光源だけ）。「コードとしてコピー」には、種類によらず `SetType`、色、強さ、環境光の色、範囲、2 つの角度と、影の 6 行（計 13 行）が、既定の値でも全部出る
- 動作確認の DemoScene: 平行光源は `Sun`。手前の 3 つの球の少し上の前に橙の点光源（`PointLight`。強さ 0.4、範囲 3 m）を、人形の右手の側の影の地面の上に青白いスポット（`SpotLight`。強さ 2.5、範囲 8 m、外側 40 度・内側 25 度）を置く（`DemoScene.cpp` の `CreatePunctualLights`）。インスペクターで種類、範囲、角度を変えると、照らし方と範囲の線が変わる。`Sun` の LightComponent を止めると、点光源とスポットの所だけが照らされる（加算のスフィアの球の縁、Marker の光る鼻、粒、背景の空は光によらずに残る）
- 簡易にしているところ（点光源とスポット）: 影を落とさない（物を通り抜けて当たる。平行光源の影も掛けない）。色をガンマのまま足すので、明るい所が早く白くなる（カメラの肩のトーンマップで和らぐ。「ポストエフェクト」の節）。16 個は場面の全体で選び、物ごとには選ばない（カメラが動くと選ばれる光が変わり、遠くの光が急に消えることがある）。粒、輪郭線、空は照らさない。光の大きさを持たない（光の中心で強さ 1 で、光のすぐ近くの面は白く飛ぶことがある）

## 影

平行光源（`Engine::LightComponent` の `Engine::LightType::Directional`。「光」の節）は、既定で影を落とす。影は、カメラから「影の距離」までを段（カスケード）に分けたシャドウマップで付く（Engine の `ShadowPass` が描き、標準の Lit と Toon のシェーダーが読む）。Game は何もしなくても、MeshRenderer で描く物は影を落とし、受ける。

```cpp
// 光の影の設定（どれも、場面を作るときに 1 回置けばよい）
Engine::LightComponent& light = sun.AddComponent<Engine::LightComponent>();
light.SetShadowDistance(30.0f); // カメラからこの深さ（m）まで影を付ける（既定 20）
light.SetShadowStrength(0.8f);  // 影の所の光を 1 − 強さ まで下げる（0〜1。既定 1）

// 物ごとの印
Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
renderer.SetShadowCastingEnabled(false);    // 影を落とさない（既定 true）
renderer.SetShadowReceivingEnabled(false); // 影を受けない（既定 true）
```

- LightComponent の影の設定: `SetShadowCastingEnabled`（影を落とすか。`IsShadowCastingEnabled` で読む）、`SetShadowDistance`（影の距離。0 より大きい値）、`SetShadowStrength`（強さ）、`SetShadowCascadeCount`（段の数。1〜4。既定 4。近くほど細かい影の絵を使う）、`SetShadowDepthBias` と `SetShadowNormalBias`（影のずらし。影の絵の 1 テクセルを単位にする。既定 1。物の上に縞が出るなら大きく、影が物から離れて浮くなら小さくする）。場面の最初の動いている平行光源（`Directional`）の設定が使われる
- 落とす物: 不透明の物と切り抜き（`Engine::AlphaMode::Cutout`）の物（テクスチャのアルファで穴の形の影）。半透明の物（透明のパスで描く物）は、印によらず落とさない。骨と表情（モーフ）で動く PMX の物は、動いた形の影を落とす
- 受け方: Lit の物は、平行光源の光が影の所で弱まる（環境光は残る）。Toon の物は、影の所がトゥーンのテクスチャの暗い端の色になる（MMD のセルフ影の見え方）
- 動作確認の DemoScene: 手前の球、人形、Marker の下に、影を受ける灰色の地面（`ShadowGround`。平面の Mesh を伸ばした物で、描くだけ。物理の床ではない）を敷いた。浮いている物の影が地面に、積む箱の影が右の床に落ちる
- インスペクター（Debug 構成）: LightComponent の見出しに、平行光源のとき、影の設定の欄（「影を落とす」「影の距離」「影の強さ」「影の段の数」「影の深度のずらし」「影の法線のずらし」）と、確かめ用の「影の段を色で見る」（段ごとに赤、緑、青、黄の色を付ける。コピーの行には出さない）が出る。MeshRenderer の見出しに「影を落とす」「影を受ける」の欄が出る。「コードとしてコピー」には、影の設定が既定の値でも全部出る（LightComponent は影の 6 行、MeshRenderer は 2 行）
- 簡易にしているところ: 影を落とすのは平行光源 1 つだけ（点光源とスポットの影は無い。「光」の節）。影の距離より遠い所には影が無い（最後の 1 割で薄める）。影の絵は 2048 × 2048 を 4 つの段で分けるので、影の縁は少しぼける（3 × 3 の PCF）。トゥーンのテクスチャの無い Toon の材質は、影が見えない（陰の色をトゥーンだけで付けるため。MMD と同じ。反射の印が on の Material は、影の中で反射が消えるので、反射の当たる所だけ影が分かる）。輪郭線は影を落とさず、受けない（影の中でも輪郭線の色のまま）。半透明の物は影を落とさない。光から見て薄い板が自分に落とす影は、ずらしの値で見え方が変わる

## ポストエフェクト

カメラ（`Engine::CameraComponent`）のポストエフェクト（ブルーム、肩のトーンマップと露出、ディザ、FXAA）のどれかを on にすると、場面を一度「場面の的」（16 ビット浮動小数の色。1 を超える明るさを残す）に描き、効果を掛けてから画面に出す（Engine の `SceneTargetPass` と `PostEffectPass`）。既定は全部 off で、全部 off のカメラの絵は前と同じ。合成の順は「場面 + ブルーム → 露出 → 肩の曲線 → ディザ → 画面」（FXAA が on なら「… → ディザ → 8 ビットの中間の的 → FXAA → 画面」）。

```cpp
Engine::CameraComponent& camera = mainCamera.AddComponent<Engine::CameraComponent>();
camera.SetBloomEnabled(true);             // ブルーム（明るい所を周りへにじませる）を使う（既定 false）
camera.SetBloomThreshold(1.0f);           // RGB の最大がこれを超えた分だけが光る（0 以上。既定 1 = 8 ビットの白）
camera.SetBloomIntensity(0.5f);           // にじみの強さ（0 以上。既定 0.5）
camera.SetToneMappingEnabled(true);       // 肩のトーンマップ（明るい所を 1 へ近づくように縮める）を使う（既定 false）
camera.SetToneMappingExposure(1.0f);      // 曲線の前に掛ける倍率（0 以上。既定 1。トーンマップが off なら使わない）
camera.SetToneMappingShoulderStart(0.8f); // 肩の始まり（0〜1。既定 0.8。これ以下の色は変えない。1 なら 1 で切るだけ）
camera.SetDitherEnabled(true);            // ディザ（8 ビットの縞を消す揺らぎ）を使う（既定 false）
camera.SetFxaaEnabled(true);              // FXAA（縁のぎざぎざを和らげる）を使う（既定 false）
```

- ブルームで光る物: 白より明るい所（光の強さを 1 より上げた面、Toon のスフィアの足し算、加算の粒の重なり、発光の強さを上げた Material（「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「発光」）、足した後の色が 1 を超えた反射とリム（同じ節の「反射」と「リム」））。1 以下の色は光らない
- 肩のトーンマップ: 色はガンマのまま、RGB の成分ごとに掛ける。露出を掛けた後、肩の始まり（既定 0.8）以下の値はそのままで、それより明るい値は 1 へ近づくようになめらかに縮める（白 1.0 は 0.926 に、1.5 は 0.994 になり、約 1.73 から白）。1 を超えて切れていた面に階調が戻る代わりに、白が少し沈む（気になれば、肩の始まりを 0.9 にするか、露出で上げる）
- ディザ: 8 ビットに丸める前に、画素の位置だけで決まる ±1 段の揺らぎを足す（時間では揺れない）。ブルームの暈のようななだらかな所の縞が消える。ちょうど 0 と 1 の色（黒い輪郭線、白）は変えない
- FXAA: 合成の後に、輝度の差で縁を見つけ、縁に直角の向きへ少しずらして読み直して、斜めの縁のぎざぎざを和らげる（MSAA の代わり。全画面のパス 1 つ）。輝度は RGB から出し、アルファは変えない。縁の無い所（輝度の差が小さい所）の色は変えない。ディザは 8 ビットに丸める合成で掛け終わっていて、その ±1 段の揺らぎは FXAA が縁と見ない。1 px の輪郭線、目のハイライト、細かい模様、テクスチャの境も少しぼけるので、既定は off
- 描く順: PostEffectPass は粒の後、画面の 2D（SpritePass）の前（全体の並びは「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「描く順」）。画面の 2D（UiImage）と字（UiText）、デバッグの線、ImGui の窓は効果の後に描くので、光らず、ディザと FXAA も掛からない
- 動作確認の DemoScene: MainCamera のブルームとディザは on（トーンマップと FXAA は off。ディザは空のなだらかな所の縞を消す。「空」の節）。回る Marker の光る鼻（発光の強さ 1。「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「発光」）、火花と、白より明るい面（Toon の球のハイライトなど）がにじむ。煙は光らない
- インスペクター（Debug 構成）: CameraComponent の見出しに「ブルーム」「ブルームの閾値」「ブルームの強さ」、確かめ用の「ブルームだけを見る」（光る所だけを黒の上に出す。コピーの行には出さない）、「トーンマップ」「トーンマップの露出」「トーンマップの肩の始まり」「ディザ」「アンチエイリアス（FXAA）」の欄が出る。「コードとしてコピー」には、ブルームの 3 行と、トーンマップの 3 行、ディザの 1 行、FXAA の 1 行が、既定の値でも全部出る
- 簡易にしているところ: 効果はブルーム、肩のトーンマップと露出、ディザ、FXAA だけ（被写界深度、MSAA、TAA などは無い）。色はガンマのまま計算する（線形の色空間ではない）。トーンマップが off か、肩の始まりが 1 なら、最後は 8 ビットの画面で 1 に切れる。にじみの段の数（5）と広がりは固定。小さく明るい物が動くと、光がちらつくことがある。どれかの効果が on のカメラは場面の的（16 ビット）に描くので、ブルームが off でも、透明の物と加算の粒の重なりの色が、全部 off のときと少し変わる（1 で切られずに混ざる）。効果のどれかが on のとき、ImGui の後に Game が足したパスは、場面の深度を使えない（場面の深度は場面の的の中にある）。ディザの 1 段は 8 ビットの裏のバッファと FXAA の中間の的（どちらも R8G8B8A8_UNORM）の物で、形式を変えたら直す。FXAA の閾値と細部のぼかしの強さ（FXAA 3.11 の既定）と、縁を探す歩数（既定の 10 歩と推測 8）は固定。FXAA を使わないカメラも、中間の的（裏のバッファと同じ大きさ。1920 × 1080 で約 8 MB）を持つ
- 効果を足すときの形: 近くの画素を出口の色の前の値（1 を超える値を含む）で読む効果は合成の前の段に、画素ごとの効果は合成のピクセルシェーダー（出口の色の前）に足す。出口の色を掛けた後の 8 ビットの色で近くの画素を読む効果は、FXAA と同じく 8 ビットの中間の的を挟んで合成の後に置く。線形の色空間にするときは、場面の的への描き方と合成の出口を一緒に変える

## 空

カメラ（`Engine::CameraComponent`）と同じ GameObject に `Engine::SkyComponent` を付けると、そのカメラの背景が、光の向きにそろった太陽のある手続きの空になる（Engine の `SkyPass`）。空は、大気の散乱の簡易形（Unity の Skybox-Procedural の式）で、画素ごとに計算する。地平線より下は地面の色。SkyComponent の無いカメラと、SkyComponent を止めたカメラは、背景の色（`CameraComponent::SetClearColor`）の 1 色のまま（絵は前と同じ）。

```cpp
Engine::GameObject& mainCamera = CreateObject("MainCamera");
mainCamera.AddComponent<Engine::CameraComponent>();
Engine::SkyComponent& sky = mainCamera.AddComponent<Engine::SkyComponent>();
sky.SetSunSize(0.04f);                                       // 太陽の大きさ（0〜1。既定 0.04。0 で太陽の円はほぼ見えない）
sky.SetSunSizeConvergence(5.0f);                             // 太陽の集まり（1〜10。既定 5。大きいほど円が小さい）
sky.SetAtmosphereThickness(1.0f);                            // 大気の厚さ（0〜5。既定 1。大きいほど散乱が強く、夕方の赤みが強い）
sky.SetSkyTint(Engine::Vector3(0.5f, 0.5f, 0.5f));           // 色味（各成分 0〜1。既定 0.5 の灰色。散乱の波長をずらして空の色を変える）
sky.SetGroundColor(Engine::Vector3(0.369f, 0.349f, 0.341f)); // 地平線より下の地面の色（ガンマの値。0 以上。既定は暗い灰褐色）
sky.SetExposure(1.3f);                                       // 空と地面の色に掛ける露出（0〜8。既定 1.3。太陽の円には掛けない）
```

- 太陽: 向きは光（`Engine::LightComponent`。Scene が使う最初の動いている平行光源）の向きの逆、色は光の色 × 強さ（LightComponent の無い場面は既定の光。点光源とスポットだけで平行光源の無い場面は、光の色が 0 なので太陽の円は消え、空の散乱は残る）。SkyComponent は太陽の向きと色を持たない（陰、影、空の太陽が必ず合う）。太陽を低くすると、空は朝夕の色になり、地平線より下に行くと暗くなる。光が暗くても、太陽の円は見える明るさにする（光の色の長さを 0.25〜1 に収めて割る）
- 描く順: SkyPass は不透明の物の後、輪郭線の前（全体の並びは「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「描く順」）。深度が消したときのまま（何も描かれていない）の画素だけを、遠い面に塗る（物の後ろの画素は計算しない）。空は深度を書かないので、輪郭線（色の A が 1 未満の物も）、透明の物、粒は、空の上に混ざる。デバッグの線と ImGui の窓は、その後に描く
- 明るさ: 空の色はガンマのまま出す。太陽の円は 1 を超えるので、カメラのポストエフェクトのどれかが on なら場面の的に残ってブルームで光り、トーンマップで縮む。全部 off なら 1 で切れる。空のなだらかな所は 8 ビットで縞が出やすいので、カメラのディザを on にするとよい（「ポストエフェクト」の節）
- 動作確認の DemoScene: MainCamera に SkyComponent を付け、地面の色を背景の色に近い明るい青みの灰色にしている（`DemoScene.cpp` の `kSkyGroundColor`。黒に近い輪郭線と暗い物が埋もれないように）。読み込んだときの視点では、空は上の端の帯だけで、背景の大半は地平線より下の地面の色（カメラを上へ向けると青い空が見える）。カメラのディザも on
- インスペクター（Debug 構成）: SkyComponent の見出しに「太陽の大きさ」「太陽の集まり」「大気の厚さ」「空の色味」「地面の色」「空の露出」の欄が出る（色の欄は 0〜1）。見出しのチェックを外すと、背景の色の 1 色に戻る。「コードとしてコピー」には 6 行が、既定の値でも全部出る
- 簡易にしているところ: 空は 1 種類（大気の散乱の簡易形）だけで、キューブマップの空、雲、星、月は無い。写実寄りなので、アニメ調の場面では、色味、地面の色、露出で寄せる。太陽の円とその周りの光は、地平線で切れる（太陽が地平線の近くにあると、円が地平線で欠ける）。カメラは地面のすぐ上にあることにしている（カメラの高さで空は変わらない）。空の色から環境光は作らない（環境光は LightComponent の値）。色はガンマのまま計算する（線形の色空間ではない）。地平線のすぐ下の帯（視線の高さ 0〜−0.02）では、空と地面の色を混ぜる（画素ごとに計算し、帯の中の空の色を高さ 0 の値にして、地平線で値が飛ばないようにしている）。空が画面の大半のときは、画素ごとの計算の分だけ重い

## 2D / UI（画面の画像）

GameObject に `Engine::UiImage` を付けると、画面に重ねる 2D の四角（HUD、メニュー、フェード、ダイアログの枠）を描く（Engine の `SpritePass`）。四角は、テクスチャ（無ければ白）に色を掛けた物で、アンカーと基準の解像度で置く（Unity の RectTransform と Canvas Scaler の考え方）。ポストエフェクトの後に描くので、ブルーム、出口の色、ディザ、FXAA は掛からない。UiImage の無い場面の絵は前と同じ。

```cpp
Engine::GameObject& icon = CreateObject("Icon");
Engine::UiImage& image = icon.AddComponent<Engine::UiImage>();
image.SetTexture(GetServices().GetAssetManager().LoadTexture("Textures/Checker.png")); // 描く絵（無ければ白で、色だけの四角）
image.SetColor(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));                   // テクスチャに掛ける色（各成分 0〜1。A で透ける。既定は白）
image.SetUvRect(Engine::Vector4(0.0f, 0.0f, 0.5f, 0.5f));                  // テクスチャのどこを描くか（左上の角の UV と幅・高さ。既定 (0, 0, 1, 1)）
image.SetAnchors(Engine::Vector2(1.0f, 1.0f), Engine::Vector2(1.0f, 1.0f)); // アンカーの最小と最大（画面に対する 0〜1。左下が (0, 0)。ここは右上の隅）
image.SetPivot(Engine::Vector2(1.0f, 1.0f));                               // ピボット（四角の中の点。左下が (0, 0)。位置と回転の基準。既定 (0.5, 0.5)）
image.SetAnchoredPosition(Engine::Vector2(-24.0f, -24.0f));                // アンカーからの位置（基準の解像度の画素。y は上向き。既定 (0, 0)）
image.SetSizeDelta(Engine::Vector2(128.0f, 128.0f));                       // 大きさ（点のアンカーなら大きさそのもの。伸びるアンカーなら足す量。既定 (100, 100)）
image.SetRotation(Engine::Math::ToRadians(15.0f));                         // ピボットの周りの回転（左回りが正。既定 0）
image.SetOrderInLayer(1);                                                  // 重なる四角の順（層 → 層の中の順 → 付けた順で、後の物が上。既定 0）
```

- 置き方: 単位は「基準の解像度の画素」で、y は上向き（画面の左下が (0, 0)）。四角の大きさは「(アンカーの最大 − 最小) × 画面の大きさ + 大きさの差」、ピボットの位置は「アンカーの最小と最大をピボットで混ぜた点 + アンカーからの位置」。アンカーを点にすると、画面の端や真ん中に付いたまま動き、伸ばすと画面に合わせて伸びる（全画面のフェードは、アンカー (0, 0)〜(1, 1)、大きさの差 (0, 0)）。`SetNativeSize()` は、アンカーを点にしてから、大きさをテクスチャの画素の大きさ × UV の大きさにする
- 基準の解像度: Scene ごとに `SetUiCanvasSettings` で置く（既定は基準 1280 × 720、合わせ 0.5。窓の既定と同じ大きさなので、既定では 1 単位 = 1 画素）。画面が基準と違う大きさなら、置き方の全部に同じ倍率を掛ける。倍率は、幅の比と高さの比を、合わせの値（0 は幅、1 は高さ）で重み付きの幾何平均で混ぜた物（0.5 なら 2 つの比の積の平方根）

```cpp
// Scene の OnLoad で（基準を 1920 × 1080 にし、縦にだけ合わせる）
SetUiCanvasSettings({ .m_referenceResolution = Engine::Vector2(1920.0f, 1080.0f), .m_matchWidthOrHeight = 1.0f });
```

- UV の四角: FW の UV の決まり（テクスチャの左上が (0, 0)、v は下向き）で、置き方の y（上向き）とは逆。Unity の UV（左下が原点）の数は v を直して写す（Unity の (x, y, 幅, 高さ) は (x, 1 − y − 高さ, 幅, 高さ)）。幅か高さが負なら、その向きに裏返して描く
- 描く順: SpritePass はポストエフェクトの後、デバッグの線の前（全体の並びは「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「描く順」）。深度を書かず、乗算済みでないアルファで混ぜる（裏返した四角も描く）。重なる四角は、層（`SetLayer`）→ 層の中の順（`SetOrderInLayer`）→ 付けた順（Scene に登録した順）で、後の物が上に出る。テクスチャが同じ四角が続くと、まとめて 1 回で描く。デバッグの線と ImGui の窓は UI の上に出る
- クリック: `image.IsScreenPointInside(GetInput().GetMousePosition())` で、マウスが描く四角の中かを見る（回転と拡大も、描くのと同じ計算。マウスの位置は画素の番号なので、画素の真ん中で見る。倍率 1 の整数の四角では、当たる画素と描く画素が同じで、隙間なく並べた四角の境目の画素は 1 つだけに当たる）。止めた UiImage は当たらない。色の A が 0 の四角は描かないが当たる（見えないクリックの所に使える）。ImGui の窓の上のクリックは、ImGui がマウスを取るので届かない。重なる四角のどれが上かと、UI の上で 3D の物へのクリック（カメラの Alt + 左ドラッグなど）を止めるかは、Game が決める
- Transform: 使わない（UiImage の値だけで置く。親子で一緒に動く入れ子は無い）。階層で UI の物を選ぶと、軸の線、F、ダブルクリック、ギズモは Transform の位置（既定は原点）に効くが、UI は動かない
- 動作確認の DemoScene: 下の端に横いっぱいに伸びる半透明の黒い帯、その上の真ん中の青いボタン、左上の暗い板、右上の少し回した市松模様のアイコン（Checker.png の左上の 4 分の 1 を、絵の大きさのまま）を置く（`DemoScene.cpp` の `CreateUiDemo` と `kUi*`）。ボタンを左クリックすると、左上の板と、その中の字が出たり消えたりする（Game の見本の Component `UiToggleButton` が、板の GameObject を `SetActive` で切り替える。Alt か右・中のボタンを押している間の左は押し始めにせず、押している間に Alt が来たら取り消す。押して同じフレームに離したタップも 1 回のクリックになる）。Debug 構成では、左右にドッキングしたシーンの窓が、左上の板の大半と右上のアイコンを隠す（「デバッグ」の窓の「シーンの窓」を外すと見える）
- インスペクター（Debug 構成）: UiImage の見出しに「テクスチャ」（画素の大きさを出すだけ）、「色」「アルファ」「UV の位置」「UV の大きさ」「アンカーの最小」「アンカーの最大」「ピボット」「位置」「大きさ」「回転」の欄と、「層」「層の中の順」（出すだけ）が出る。アンカーは、最小 ≤ 最大になる値だけを置く。「コードとしてコピー」には 9 行が、既定の値でも全部出る（テクスチャは大きさのコメント）
- 簡易にしているところ: 四角とテクスチャと色だけ（角丸、9 スライス、四角の切り抜き（マスク）は無い。字は「文字」の節の UiText）。UI の入れ子、画素にそろえる印、点のサンプラー（ドット絵）、Unity の Expand と Shrink の合わせ方、ワールドの空間に置く 2D は無い。倍率が 1 でない画面では、四角の縁が画素の間に来て少しにじむ。テクスチャは端を伸ばす線形のサンプラー（ミップあり）で読む

## 文字

画面に重ねる字のための、字体と字のアトラス（`Engine::Font`。`Engine/Graphics/Font.h`）。字体は Windows の DirectWrite でシステムのフォントから開き、字は求められたときに 1 字ずつ SDF（符号付きの距離の場。縁からの距離を、中が大きく外が小さい値にした画素）にして、1 チャンネルのテクスチャ（アトラス）に入れる。外部のライブラリは使わない。

```cpp
// Scene の OnLoad の中（m_font は Scene のメンバの std::shared_ptr<Engine::Font>。Font は持っている間だけ残り、手放すとアトラスも消える）
m_font = GetServices().GetAssetManager().LoadFont(L"Yu Gothic UI"); // 無い PC では Error と nullptr
if (m_font) {
    m_font->EnsureGlyphs(Engine::DecodeUtf16(L"スコア 0123456789")); // 先に入れておくと、初めて出すフレームが重くならない
}
```

- 読み方: `GetServices().GetAssetManager().LoadFont(L"Yu Gothic UI")`（太字は `LoadFont(L"Yu Gothic UI", Engine::FontWeight::Bold)`）。ファミリーの名前は DirectWrite の名前（英字の大文字小文字は区別しない）。その PC に無い字体と、DirectWrite を使えないときは、Error を出して nullptr を返す（止まらない）。ファイルの字体（フォントを同梱する形）は読めない
- 字の入れ方: `font->EnsureGlyphs(字の番号の列)` で、まだ無い字だけを入れる（UTF-16 の文字列は `Engine::DecodeUtf16`（`Engine/Utility/StringConvert.h`）で字の番号にする。サロゲートの対は 1 字、対になっていないサロゲートは U+FFFD）。1 字につき、字形を 1 em = 192 画素で 1 ビットにして距離を測るので、Release で 1〜4 ms、Debug で 5〜20 ms ほどかかる（2026-10 に開発の PC で、かなと漢字で測った値）。初めて出す字の多い文は、場面の読み込み（`OnLoad`）で入れておく
- アトラス: 1 em = 48 画素、縁から内と外へ 6 画素までの距離を 0〜255 にした R8 のテクスチャ（`Texture::CreateWritableR8`。2048 × 2048 で 4 MB）に、棚詰めで入れる（かなと漢字で約 1,100 字）。満ちたら同じ大きさのページを足す。字を外す口は無い（Font を手放すと全部消える）。決まりは `FontAtlasSettings`（Font を作るときに渡す。`LoadFont` は既定の値）。字ごとの UV の四角、基準線からの字の四角、送りの幅は `font->FindGlyph(字の番号)` で読める
- 字体に無い字: 字体の .notdef（四角に × など）の字形で入れ、字ごとに 1 回だけ Warn を出す（絵文字など。Yu Gothic UI は常用の漢字と記号を持つ）。制御文字（改行、タブなど U+0000〜U+001F と U+007F）は入れない
- 作れない字: 画素化かページの作成に失敗した字と、ページより大きい字形は、送りの幅だけの字にして、字ごとに 1 回 Error を出す（その字を求めるたびに `EnsureGlyphs` は false を返す）
- 終わり: AssetManager の Finalize で、まだ使われている Font の Warn を出し、Font からデバイスを外す（その後に入れようとした字は、Error を 1 回出して送りの幅だけの字になる。作ったページは、そのまま描ける）
- R8 のテクスチャ: Game が `Texture::CreateWritableR8` で作った R8 のテクスチャは、シェーダーで読むと (r, 0, 0, 1) になるので、UiImage や Material に付けると赤く出る（字のアトラスのページは Font が持つ物で、UiImage には付けない）
- 簡易にしているところ: カーニングと合字（字形の置き換え）は無い（字の番号ごとに 1 つの字形）。代わりの字体（フォールバック）は無い。フォントのファイルを読む口は無い（システムのフォントだけ）。1 チャンネルの SDF なので、大きく描くと細い角が少し丸くなる。アトラスにミップは無い。読むのはメインのスレッドだけ

画面に重ねる字は、GameObject に `Engine::UiText`（`Engine/Scene/Components/UiText.h`）を付けて描く。四角は UiImage と同じ置き方（アンカー、ピボット、位置、大きさ、回転。基準の解像度の画素）で、その中に字を並べる。字は、アトラスの SDF から SpritePass が UiImage と同じ並びで描く（ポストエフェクトの後。ブルーム、出口の色、ディザ、FXAA は掛からない）。

```cpp
// Scene の OnLoad の中（m_font は上の LoadFont で読んだ物）
Engine::GameObject& title = CreateObject("Title");
Engine::UiText& text = title.AddComponent<Engine::UiText>();
text.SetFont(m_font);                                                       // nullptr なら描かない
text.SetText(L"DirectX11 Framework のデモ");                                // 文は UTF-16（L"..."）。改行は \n
text.SetFontSize(40.0f);                                                    // 1 em の大きさ（基準の解像度の画素）
text.SetOutlineColor(Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f));
text.SetOutlineWidth(3.0f);                                                 // 縁取りの太さ（基準の解像度の画素。0 で無し）
text.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
text.SetAnchors(Engine::Vector2(0.5f, 1.0f), Engine::Vector2(0.5f, 1.0f)); // 画面の上の真ん中に付ける
text.SetPivot(Engine::Vector2(0.5f, 1.0f));
text.SetAnchoredPosition(Engine::Vector2(0.0f, -20.0f));
text.SetSizeDelta(Engine::Vector2(800.0f, 56.0f));
text.SetWrapEnabled(false);                                                 // 改行の所だけで行を変える
```

- 並べ方: 四角の左上から、行送り（字体の行の高さ × 字の大きさ × `SetLineSpacing`）、横の揃え（`SetHorizontalAlignment`。左・真ん中・右）、縦の揃え（`SetVerticalAlignment`。字の塊を上・真ん中・下）で並べる。改行は `\n`（`\r\n` と `\r` も）。タブとほかの制御文字は飛ばす。四角の幅で折り返し（`SetWrapEnabled(false)` なら改行だけ）、折る所は字の間（日本語）と英字の語の前の空白で、1 行より長い語は語の中で折る。折った所の空白は次の行に出さない。四角からはみ出した字は切らない。カーニングは無い（Yu Gothic UI の送りの幅のまま）
- 禁則: 行の頭に「。」「、」「」」「）」「？」「！」「・」「ー」「っ」「々」など（W3C の JLREQ の行頭禁則の字）が来るときと、行の終わりに「「」「（」など（行末禁則の字）が来るときは、前の字と一緒に次の行へ送る（続いても、まとめて送る。ぶら下げはしない）。送ると前の行が空になるときは、禁則を見ずに折る
- 縁取り: `SetOutlineWidth` と `SetOutlineColor`（既定は黒で、太さ 0 なので出ない）。字の外の輪として描く（半透明の字の中に縁取りの色は出ない）。太さの上限は字の大きさ × 5/48（アトラスの広がり 6 画素から、滑らかにする分を引いた所）で、越えたら上限で描く。縁取りのある字は、全部の字の縁取りを先に、字の中を後に描くので、隣の字の縁取りが前の字の中に重ならない
- 字の縁: SDF を画面の上での値の変わり方で滑らかにするので、拡大しても縮めても、縁の滑らかな所は 1 画素ほど。字の大きさがアトラスの 1/4（12 画素）より小さいと、縁がちらつくことがある
- 描く順と重なり: UiImage と同じ（層 → 層の中の順 → 積んだ順で、後の物が上）。ボタンの上に字を出すには、字の層の中の順をボタンより大きくする
- 字を入れる時: `SetText` と `SetFont` で、文の字（制御文字を除く）をアトラスに入れる（初めての字が多いと、そのフレームが重い。場面の読み込み（`OnLoad`）で済ませる）
- 色の A: 字の色の A が 0 で縁取りも無ければ描かない。字の A が 0 でも縁取りがあれば、縁取りだけを描く
- インスペクター（Debug 構成）: UiText の見出しに、フォント（ファミリーと太さ、字の数、アトラスの枚数）、文（読むだけ。文の欄は無い）、「字の大きさ」「色」「アルファ」「縁取りの色」「縁取りのアルファ」「縁取りの太さ」「横の揃え」「縦の揃え」「行の間隔」「折り返し」と、置き方の 6 つの欄、「層」「層の中の順」（出すだけ）が出る。「コードとしてコピー」は、`SetText(L"...")`（`\`、`"`、改行、タブは逃がす）と値の 16 行と、フォントのコメント 1 行
- 動作確認の DemoScene: 上の真ん中に黒い縁取りの白い題名、下のボタンの上に「板を出し入れ」、左上の板の中に折り返しと禁則の見本の文（禁則が無ければ 2 行目の頭が「、」になる所を「で、」から始める）を置く（`DemoScene.cpp` の `CreateUiDemo` と `kUi*`。字体はシステムの Yu Gothic UI）。題名は上の真ん中、板は左上の隅に付くので、幅 ÷ 高さが約 1.45 より小さい窓（4:3 など）では題名の左の端が板に重なり、約 1.27 より小さいと板の字にも重なる（基準 1280 × 720、合わせ 0.5 の決まりどおり）
- UiText の簡易にしているところ: 当たりの確かめ（`IsScreenPointInside`）は無い（ボタンは UiImage で作る）。字ごとの色（リッチテキスト）、字の影、ルビ、縦書き、字の大きさの自動の合わせは無い。字の並べ方は、毎フレーム作り直す（四角の幅が窓の大きさで変わるため）

## 描画の確かめの道具

描画を確かめるための道具。どれも Release にもある（デバッグ機能として `ENGINE_DEBUG_TOOLS` で囲まない。Hub の project-rules.md の FW-DBG-001 の「囲まない物」の項目）。Release の絵（LT の絵の比べ）でも使うため。

### パス名のマーカー

- `RenderSystem::Draw` は、パスを 1 つずつ GPU のマーカー（`ID3DUserDefinedAnnotation` の BeginEvent / EndEvent）で囲む。パスの前の `PrepareMorphOffsets`（頂点モーフの差分の写し）と `BeginFrame`（消去と FrameCB の写し）も囲む
- 見方: RenderDoc で exe を起動して 1 フレームをキャプチャすると、Event Browser に `PrepareMorphOffsets`、`BeginFrame`、`ShadowPass` … `SpritePass` が描く順に並ぶ（Debug 構成では `DebugLinePass` と `ImGuiPass` も）。ツールが付いていなければ、マーカーは何もしない
- Game のパスの名前: `IRenderPass::GetMarkerName` を上書きし、クラスの名前のリテラルを返す（上書きしないパスは `RenderPass` になる）

```cpp
class MyPass final : public Engine::IRenderPass {
public:
    // ...（Initialize、Finalize、Draw、OnResize）
    [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"MyPass"; } // パスより長く生きる文字列（リテラル）を返す
};
```

- パスの中を細かく分けるとき: `Engine/Graphics/GpuMarkerScope.h` の `Engine::GpuMarkerScope` を、名前を付けた変数で持つ（生きている間が 1 つの区切りになる。一時オブジェクトで書くとすぐ閉じるので、コンパイラーが知らせる）。D3D11 の型を含むので、Graphics/ と Render/ の外では .cpp から include する
- 注釈の口（`ID3DUserDefinedAnnotation`）が取れない環境では、起動のときに Warn を 1 回出し、マーカーは何もしない（描画は変わらない）

### スクリーンショット

- `Application::RequestScreenshot()` で、そのフレームの絵を PNG に撮る。名前は自動（`Screenshot_YYYYMMDD_HHMMSS_mmm.png`。ローカル時刻）で、`ApplicationSettings::m_screenshotDirectory` のフォルダ（Main.cpp で、実行ファイルの隣の `Screenshots/`）に書く。同じ名前があれば `_2`、`_3` … を付け、上書きしない。`RequestScreenshot(path)` は、そのパスに書く（同じ名前は上書きする）。どちらも、フォルダが無ければ作る
- 撮る時: そのフレームの全部のパスを描いた後、Present の前に裏のバッファを読み、Draw の後に WIC で PNG（24 ビットの RGB。アルファは捨てる）に書く。書けたら、保存したパスを Info のログに出す
- 見本: GameMain の F9（Debug と Release。「動作確認の DemoScene」の節の表）。どのキーで撮るかは Game が決める
- Debug 構成では ImGui の窓も写る（画面に見えているとおり。窓の無い絵が欲しいときは、窓を閉じてから撮る）
- 撮るフレームは、GPU を待ち、PNG を書く分も止まる。1 フレームに 1 枚まで（同じフレームの 2 回目は Warn を出して捨てる）
- ImGui が文字の欄を使っている間は、キーがゲームに届かないので、F9 も効かない（Esc と同じ）
- 色はガンマのまま（画面と同じ値）で書き、gAMA と sRGB のチャンクは WIC の既定のままにする。書く手順は DirectXTK の ScreenGrab.cpp の形にした

## シェーダーの読み直し（Debug）

Debug 構成で、アプリを止めずに、標準のシェーダー（`EngineAssets/Shaders/` の .hlsl と .hlsli）の直しを見るための道具。デバッグ機能なので、`ENGINE_DEBUG_TOOLS` の中だけにある（Release には無く、Release の exe は `D3DCOMPILER_47.dll` を読み込まない。Hub の project-rules.md の FW-DBG-001）。

- 使い方: リポジトリの `EngineAssets/Shaders/` の .hlsl か .hlsli を直して保存し、アプリの窓で F5 を押す（「デバッグ」の窓の「シェーダー」の見出しのボタン「読み直す（F5）」でも同じ）。Draw の後に、表（RenderSystem.cpp の `kStandardShaders`）が使う 25 本の .hlsl を 1 本 1 回ずつコンパイルし直し、次のフレームから新しいシェーダーで描く（`Application::RequestShaderReload`）
- 全部か無しか: 全部をコンパイルでき、C++ と食い違わないときだけ、全部を一度に入れ替える。1 本でも失敗したら、全部前のシェーダーのまま動く。誤りの行（`<パス>(行,列): error X…`）はログの Error と、見出しの中に出る（include の中の誤りにもフォルダが付く。同じ行は 1 回だけ）。警告だけなら入れ替え、Warn に出す
- 旗: Debug の FxCompile（`/Od /Zi`）と同じで、ビルドの .cso と同じ命令になる
- 止まる時間: 全部をコンパイルするので、1〜2 秒止まる（次のフレームの経過時間は、Time の上限の 0.1 秒で切れる）
- 直せない変更（C++ の側も変える直し。断って、「ビルドし直して、アプリを起動し直す」と出す）: 起動したときの .cso が使っていなかった cbuffer やテクスチャ、サンプラーを使い始める、cbuffer の大きさや変数の位置と型を変える（変数を足す、名前を変える、uint を float にする、`#pragma pack_matrix` で行列の向きを変える、cbuffer の配列の大きさに使う `SHADOW_MAX_CASCADES`、`SKIN_MAX_BONES`、`SKIN_ROWS_PER_BONE`、`PUNCTUAL_LIGHT_MAX_COUNT` を変える）、資源の番号と種類を変える（比べるサンプラーとふつうのサンプラー、テクスチャの要素の型）、VS の入力を変える、PS の出す先を変える（`SV_TARGET` の番号と成分の数、`SV_DEPTH` を足す）。入口の名前を `main` から変えると、コンパイルの誤りで断る。比べる相手は、起動したときに読んだ .cso の形（使わなくなった cbuffer と資源は許すので、色を定数にする、影を切るといった直しは通る）
- VS と PS のつなぎ: VS の出力と PS の入力は、表の行ごとに、PS の入力が VS の出力に収まるかを確かめる（シェーダーの中だけで決まるので、`VS_OUT` と `PS_IN` に同じ要素を足す直しは通る。合わない直しは「つなぎが合わない」で断る）
- 見つけられない変更（入れ替えるが、絵がおかしくなる）: C++ と値をそろえた `static const` のうち、cbuffer の形に出ない物（`SHADOW_ATLAS_SIZE`、`SHADOW_ATLAS_TILES_PER_ROW`、`SPHERE_MODE_MULTIPLY`、`EMISSION_MASK_BASE_COLOR_ALPHA` など）、描く頂点の数と並び方。新しい .hlsl は、表に無いので読み直さない（ビルドし直す）
- ビルドし直したら、アプリを起動し直す（読み直しが比べる相手は、起動したときに読んだ .cso の形なので）
- 読み直した物は、アプリを閉じると消える（`Build/` の .cso は変わらない。次の起動では、ビルドの .cso を読む）
- 元のフォルダ: 実行ファイルのフォルダ（`Build/<Platform>/<Configuration>/`）から 3 段上の `EngineAssets/Shaders`（Main.cpp の `ApplicationSettings::m_engineShaderSourceDirectory`）。exe を `Build/` の外に写すと見つからない（F5 を押したときに Error）
- ImGui が文字の欄を使っている間は、キーがゲームに届かないので、F5 も効かない（窓のボタンは使える。Esc、F9 と同じ）
- Game が自分のシェーダーを持つ形（LoadShader）は、まだ無い。作るときの形は、GameDevHub の `Projects/DirectX11_Framework/architecture.md` の「無い API」の LoadShader の項

## 資産の窓（Debug）

Debug 構成で、`AssetManager` が読んだ資産（テクスチャ、Mesh、モーション、音）のキャッシュを並べて見る窓（`Engine::AssetDebugPanel`。`Engine/DebugTools/AssetDebugPanel.h`）。Scene を切り替えても解放されない資産、何度も読み直している資産、MMD のモデルのテクスチャを確かめるのに使う。デバッグ機能なので、`ENGINE_DEBUG_TOOLS` の中だけにある（Release には無く、絵も変わらない。Hub の project-rules.md の FW-DBG-001）。

- 出し方: 「デバッグ」の窓の「資産の窓」にチェックを入れる（起動したときは出さない。窓の × でも閉じる。保存しない）。最初は画面の下の真ん中に浮かぶ（動かした位置と大きさは imgui.ini に残る）
- 一番上: 種類ごとの「使われている数 / キャッシュの数」と、テクスチャの推定のメモリ（幅 × 高さ × 4。ミップがあれば 4/3 倍）と音のメモリ。パスの絞り込みの欄（英字の大文字と小文字は区別しない）と、「解放済みも出す」
- 表（種類ごとの見出しを開く）
  - パス: `Assets` からの相対パス（Game が `LoadTexture` などに書く形）。右クリックの「パスをコピー」で、クリップボードに入る
  - 持ち主: その資産を持っている物の数（`shared_ptr` の数。テクスチャは Material、ParticleEmitter、UiImage、Mesh は MeshRenderer、モーションは Animator、音は AudioSource と鳴っている声など）。0 は解放済み（灰色。「解放済みも出す」のときだけ出す）。Scene を切り替えた後も 0 にならない物は、どこかが持ち続けている
  - 読んだ回数: ファイルから読んだ回数。解放されてから同じパスを読み直すと増える（使われている間に読んでも、同じ物を返すので増えない）。Scene を切り替えるたびに増える物は、毎回読み直している
  - 中身: テクスチャは幅 × 高さとミップの段の数と推定のメモリ、Mesh は頂点・三角形・サブメッシュの数と、骨・モーフ・物理の有無、モーションは最後のフレームとキーの数と、骨とモーフのトラックの数、音は長さ・チャンネル・周波数・バイト数
- テクスチャ: 行の左に 32 px の縮小（縦横の比は保つ）を出し、載せると 256 px で出す。「読み直す」を押すと、そのフレームの描画の後に、リポジトリの `Assets/` の同じパスのファイルから、同じテクスチャの中身を作り直す（`ApplicationSettings::m_projectAssetSourceDirectory`。Main.cpp で、実行ファイルの 3 段上の `Assets` にしている。ボタンに載せると、読むフォルダが出る）。その Material と MeshRenderer は、次のフレームから新しい絵で描く。大きさが変わってもよい。読めなければ（ファイルが無い、壊れている）ログに Error を出して前の絵のまま
  - 読み直した絵は、そのテクスチャが使われている間だけ残る。解放された後に（Scene の切り替えなど）`LoadTexture` で読むと、実行ファイルの隣の `Assets/`（ビルドのときに写した物）の絵に戻る。アプリを閉じても消える。ビルドすると写る
  - `LoadModel` が、読んだときのテクスチャの透ける画素で決めた Material のアルファの使い方（`AlphaMode::Blend`）は、読み直しても変わらない（透ける画素の有る無しを変えたら、ビルドしてから起動し直す。試すだけなら、シーンの窓のインスペクターの MeshRenderer の「アルファの使い方」で直せる）
- 音: 「鳴らす」で、その音を効果音のバスで鳴らす（試しの声は 1 つで、ほかの音を鳴らすと前の試しは止まる）。鳴っている間は「止める」になる。鳴っている間は、その音の持ち主が 1 つ増えて見える。音の機器が無いときは押せない
- 窓が持つ物: 縮小を描いたテクスチャは、ImGui が同じフレームの描画で読むので、そのフレームの描画の後まで持つ（次のフレームの Scene の切り替えより前に手放すので、窓を開いても資産の寿命と読んだ回数は変わらない。持ち主の数は、窓が持つ分を数えない）
- 簡易にしているところ: Mesh の絵と、モーションの試しの再生は無い（Scene に置いて見る）。標準のシェーダーと Engine の資産、キャッシュに無い Material（`LoadModel` が呼ぶたびに作る）は出さない。フォント（`LoadFont`）と字のアトラスのページも出さない（テクスチャの推定のメモリにも入らない）。ファイルの変化を見て自動で読み直すことはしない（「読み直す」を押す）。数百の項目までを想定し、行を間引いて出す仕組みは使わない

## コルーチン

順に起きる処理（待ってから動く、数フレームかけて動かす、演出の流れ）を、状態の変数を持たずに書くための仕組み（`Engine/Scene/Coroutine.h`。C++20 の `co_await`）。コルーチンは、始めた Component が持つ。

```cpp
#include "Engine/Scene/Component.h" // Engine/Scene/Coroutine.h も入る

class Lamp final : public Engine::Component {
private:
    void OnStart() override { m_blink = StartCoroutine(Blink()); }

    Engine::Coroutine Blink() {
        for (;;) {
            co_await Engine::WaitForSeconds(2.0f); // 時間の倍率を掛けた 2 秒（倍率 0 の間は進まない）
            SetLit(false);
            co_await Engine::WaitForFrames(3); // 動いている 3 フレーム
            SetLit(true);
        }
    }

    Engine::CoroutineHandle m_blink; // StopCoroutine(m_blink) で止める
};
```

- 書き方: Component のメンバ関数を、`Engine::Coroutine` を返す関数にし、中で待ちの物を `co_await` する。`StartCoroutine` で始め、返る `Engine::CoroutineHandle` で止める（`StopCoroutine`）。`StopAllCoroutines`、`HasCoroutine`（終わっておらず止めてもいないか）もある。どれも Component の protected の関数で、自分のコルーチンだけを始めて止める
- 待ちの物（`co_await` できる物）
  - `WaitForSeconds(秒)`: 時間の倍率を掛けた時間で待つ。`WaitForSecondsRealtime(秒)`: 倍率を掛けない時間で待つ（ポーズの中の UI など。倍率を掛けない経過時間の合計で待つので、実時間の時計ではない。1 フレームの経過時間は 0.1 秒までなので、処理落ちやブレークポイントの後は遅れる）
  - `WaitForFrames(数)`: Component が動いているフレームを数える（1 で次のフレーム）
  - `WaitUntil(条件)`: 条件が true になるまで。`WaitWhile(条件)`: 条件が true の間。条件は、co_await の時と毎フレーム 1 回ずつ見る（状態を変えないラムダにする）
  - `WaitForNextFrame()`: 次のフレームまで待ち、そのフレームの経過時間（倍率を掛けた秒）を返す（`elapsed += co_await Engine::WaitForNextFrame();`）。`WaitForNextFrameRealtime()` は倍率を掛けない秒
  - 子のコルーチン: `co_await Recover();`（その場で始め、終わるまで待つ。子が終わったフレームに、親がそのまま続く）。子の枠の持ち主は `co_await` の式に移るので、変数に入れておいた `Engine::Coroutine` を `co_await std::move(x)` すると、x は空になる
  - 待つ条件が初めから満たされていれば止まらない（0 秒、0 フレーム、true の条件）。待ちの物を自分で作るときは `Engine::CoroutineWait` を継ぐ
- 動く時: `StartCoroutine` の中で、最初の `co_await` まで動く（Component が無効の間も、OnStart の前も。OnAwake で始めると、最初の区間は OnAwake の中で動くので、ほかの Component を探すのは OnStart からにする）。続きは、OnStart が済んだ後の毎フレーム、全部の Update の後、LateUpdate の前に動く（Unity と同じ位置）。待ち始めたフレームには動かない（次のフレームから。`IGame::OnUpdate` で始めた物も同じ。OnLoad で始めた物は、最初のフレームから）。1 つのコルーチンは、1 フレームに 1 回だけ再開する
- 止まる時: Component か GameObject が動いていない間（`SetEnabled(false)`、`SetActive(false)`、親が無効）は進まず、待つ時間も数も進まない（コルーチンの中で自分を無効にすると、同じ Component の残りのコルーチンも、そのフレームから進まない）。動き始めると続きから動く（消したいときは、OnDisable で `StopAllCoroutines` を呼ぶ）。コルーチンの中から止めると、次の `co_await` で必ず止まる（すぐ満たされる待ちと子の `co_await` でも止まり、その後へは進まない。子の中で止めたときは、子が終わっても親へ戻らない）
- 破棄: Component を取り除くとき、GameObject を破棄するとき、Scene を下ろすときに、その Component の OnDestroy の前に、その Component のコルーチンを全部壊す（ほかの Component の OnDestroy より後になることがある。OnDestroy の中で始めても動かない。Warn を 1 行出す）。Scene を下ろす途中（OnDestroy の中）で作った GameObject は OnDestroy を呼ばずに破棄されるが、そのコルーチンも、メモリを放す前に壊す
- 時間: 経過時間は、毎フレームの再開の段が渡す（待ちの物は Time を読まない）。時間の倍率は、IGame の側（GameMain など）から `Engine::Time::SetTimeScale` で変える（Component からは Time を呼ばない。FW-ARC-005）。Debug 構成では、「デバッグ」の窓の「時間」の見出しで倍率を変えられる（保存しない）
- 動作確認の DemoScene: C キーで、奥の左のマーカーが、上がる → 止まる（倍率あり）→ 1 回転する → 止まる（倍率なし）→ 下りて弾む、の順に動く（`Source/Game/Components/HopSequence.cpp`。動きの 3 つは、子のコルーチンとして待つ Tween。「Tween」の節）。動いている途中で C を押すと、初めから動き直す
- 気を付けること
  - 引数は値で受ける（参照で受けると、待つ間に呼び手の値が消える）
  - 待つ前に取ったほかの物の参照とポインタを、待った後に使わない（待つ間に破棄されることがある）。ほかの物は `Engine::GameObjectHandle` で覚え、使うたびに `Resolve` する
  - キャプチャのあるラムダをコルーチンにしない（ラムダの物が先に消える）。メンバ関数か、値の引数を受ける関数にする
  - 始める物と `co_await` する子は、自分のメンバ関数か、値の引数だけを受ける関数にする。ほかの Component のメンバ関数のコルーチンは、その Component が先に消えると壊れたメモリを読む（ほかの Component の処理を待つときは、その Component の public の関数を呼んで中で始めてもらい、`Engine::GameObjectHandle` と `WaitUntil` で待つ）
  - 待ちの物は、`co_await` の式の中で毎回作る（終わった待ちの物を取っておいて `co_await` し直しても待たないので、それだけのループは止まらずに固まる）
  - 作っただけで `StartCoroutine` に渡さない `Engine::Coroutine` は、動かずに壊れる（捨てるとコンパイラーが警告する）
  - `WaitForFrames(0)` だけを回すループは、止まらずに固まる（0 は待たない）
  - 始めるたびに、コルーチンの枠を 1 つ new する。毎フレーム始めるような使い方はしない
  - 中で投げた例外は、Update の中で投げたのと同じく呼び手（`StartCoroutine` か毎フレームの再開）へ抜ける。子の中で投げた例外は、親の `try` / `catch` では受けられない。Visual Studio のステップ実行では、`co_await` の所で再開の段に戻って見える
- 簡易にしているところ: 固定ステップに合わせて待つ物（Unity の `WaitForFixedUpdate`）と、フレームの最後まで待つ物は無い。コルーチンを持てるのは Component だけ（Scene と Game のサービスは持てない）。インスペクターにコルーチンは出ない

## Tween

値を時間で動かす仕組み（`Engine/Scene/Tween.h`）。Tween はコルーチンの関数（`Engine::Coroutine` を返す）なので、`co_await` で終わるまで待つか、`StartCoroutine` で並べて動かす。曲線は `Engine/Utility/Math/Ease.h` の `Engine::Ease`。

```cpp
#include "Engine/Scene/Tween.h"

// 終わるまで待つ（子のコルーチン）。apply は、曲線を通した 0〜1 の値を受ける
co_await Engine::Tween(0.25f, Engine::Ease::OutQuad, [this](float t) { SetHeight(kHopHeight * t); });

// 2 つの値の間を補間して渡す（float、Vector2〜4、Quaternion は Slerp）
co_await Engine::TweenValue(GetTransform().GetLocalPosition(), target, 0.5f, Engine::Ease::InOutCubic,
    [this](const Engine::Vector3& position) { GetTransform().SetLocalPosition(position); });

// 並べて動かす（待たない）。値 1 つに鍵を 1 つ持ち、前の Tween を止めてから始める
RestartCoroutine(m_fadeTween, Engine::TweenValue(1.0f, 0.0f, 0.3f, Engine::Ease::OutSine, [this](float alpha) { SetAlpha(alpha); }));

// ポーズの中の UI は、倍率を掛けない時間で動かす
co_await Engine::TweenRealtime(0.2f, Engine::Ease::OutBack, [this](float t) { SetScale(t); });
```

- 関数: `Tween(秒, 曲線, apply)` は曲線を通した 0〜1 の値を、`TweenValue(from, to, 秒, 曲線, apply)` は from と to の間を補間した値を、apply に渡す。`TweenRealtime`、`TweenValueRealtime` は時間の倍率を掛けない時間で進む（倍率 0 の間も進む）
- 渡す時: 始めたその場（最初の区間）で 0（`TweenValue` は from そのもの）を 1 回渡し、その後は毎フレームの再開の段（Update の後）で渡す。倍率 0 の間も、同じ値を毎フレーム渡す。経過が長さに届いたフレームに 1（`TweenValue` は to そのもの）を渡して終わる。長さが 0 以下なら、その場で 1 を 1 回渡して終わる（NaN と ±inf はアサートで止め、Release では 0 として扱う）
- 曲線（`Engine::Ease`）: `Linear` と、`Quad`、`Cubic`、`Quart`、`Quint`、`Sine`、`Expo`、`Circ`、`Elastic`、`Back`、`Bounce` の 10 の族の `In`（始めがゆっくり）、`Out`（終わりがゆっくり）、`InOut`（両方がゆっくり）。名前は `InQuad`、`OutQuad`、`InOutQuad` の形。`Engine::EvaluateEase(曲線, t)` で、Tween の外でも使える。式は Robert Penner の Easing Equations。Back のはみ出しの量と Elastic の周期と振幅は、Penner の既定に固定している
- 補間: float は `Engine::Math::Lerp`、Vector2〜4 は `Engine::Lerp`、Quaternion は `Engine::Slerp`。色（Vector4）は、ガンマのまま（画面と同じ値で）成分ごとに混ぜる
- 書き合わないようにする: 同じ値を 2 つの Tween が動かすと、毎フレーム交互に書く。値 1 つに `Engine::CoroutineHandle` を 1 つ持ち、`RestartCoroutine(鍵, Tween)` で始める（鍵の物を止めてから始め、鍵を新しい物にする。Tween でないコルーチンにも使える）
- 止める・動いていない間: コルーチンと同じ（止めると、その時の値で止まる。Component か GameObject が動いていない間は進まない）
- 動作確認の DemoScene: C キーの `HopSequence`（上がるのが OutQuad、回るのが InOutCubic、下りるのが OutBounce。C を押すたびに `RestartCoroutine` で前の流れを止めて始め直す）
- 気を付けること
  - apply が `this` を捕まえるのは、自分の Component のメンバを書くときだけにする。ほかの物を書くときは `Engine::GameObjectHandle` を捕まえ、apply の中で毎回 `Resolve` する（解決できなければ何もしない）
  - apply は局所の変数を参照で捕まえない（`[&]` にしない。並べて動かすと、呼んだ関数を抜けた後も動く）
  - Back と Elastic の値は、途中で 0〜1 の外にはみ出す（`TweenValue` では from と to の外に出る。大きさや透明度に使うときは、負になってよいかを考える）
  - `TweenValue` は、曲線の値がちょうど 1 になったフレームでは、最後のフレームでなくても to そのものを渡す（終わりがゆっくりの曲線（InOut の族と Out の族の多く）は、float の丸めで最後より少し前から 1 になる。OutElastic と OutBack は、途中で 1 をちょうど通るフレームがある）。Quaternion の内積が負の組では、そのフレームで符号が反対の四元数から to に変わる（回転としては同じ）
  - 長さ 0 以下の Tween は待たない。それだけを回すループ（長さを 0 にした往復など）は、止まらずに固まる（`WaitForFrames(0)` だけを回すループと同じ）。apply の中から同じ形の Tween を始め直す形は、始めるたびに呼び出しが入れ子になり、スタックがあふれて落ちる
  - Tween 1 つごとに、コルーチンの枠を 1 つ new する。毎フレーム始めるような使い方はしない
- 簡易にしているところ: Back と Elastic の量を変える口、Transform などの決まった先に書く Tween、曲線をインスペクターで試す窓は無い

## コードとしてコピー

Debug 構成のインスペクターで直した値を、ソースに書き戻すための機能。値は保存しないので、残したい値はコピーして、Scene の `OnLoad` に貼る。

- インスペクターの上の「コードとしてコピー」のボタンで、選んだ GameObject 全体（Transform と全部の Component）をコピーする。Transform か Component の 1 つだけなら、その見出しを右クリックし、メニューの「コードとしてコピー」を押す（閉じた見出しでもよい）。コピーすると、ボタンか、右クリックした見出しの横に「コピーした」が 2 秒出る
- 貼る場所は、Scene の `OnLoad` で、その GameObject を組み立てたコードの後ろ。どの行も、組み立てた後で値を上書きする呼び出しになっている（例: `thrownCube.GetTransform().SetLocalPosition(...);`、`thrownCube.GetComponent<Engine::Rigidbody>().SetMass(1.0f);`）
- 変数名は、GameObject の名前の先頭を小文字にしたもの（`ThrownCube` → `thrownCube`）。組み立てたコードの変数名と違うとき（`MainCamera` の変数が `camera` など）は、貼った後に置き換える。名前が識別子にならないときは `gameObject` になる
- カメラの位置と向きを写す: カメラの操作（「カメラの操作」の節）で決めた視点を残すときは、階層で MainCamera を選び、Transform の見出しを右クリックして「コードとしてコピー」を押す（`mainCamera.GetTransform().SetLocalPosition(...);`、`SetLocalRotation(...)`、`SetLocalScale(...)` の行になる）。`mainCamera` を、組み立てたコードの変数名（DemoScene では `camera`）に置き換え、カメラを組み立てたコードの後ろに貼る
- ギズモで動かした物を写す: ギズモ（「ギズモ（Debug）」の節）で動かした・回した・大きさを変えた値は、Transform の行の `SetLocalPosition(...)`、`SetLocalRotation(...)`、`SetLocalScale(...)` に出る（離したときに、位置を 0.001 m、回転を度で 0.01、大きさを 0.001 刻みに丸めてある。親の下の物もローカルの値。回転の度はインスペクターの欄に出ている度）
- 行は 3 種類ある
  - 貼れば効く呼び出し: 設定の値（Rigidbody の質量、Collider の形と大きさ、カメラの画角、ライトの色など）。既定値と同じ値も全部出す
  - `//` を付けた呼び出し: その瞬間の状態（Rigidbody の速度）と、無効にした Component と GameObject（GameObject は上のボタンの全体のコピーだけ）。`//` と、行の終わりの説明（`その瞬間の値`、`無効`）を消せば効く
  - 値のコメント: セッターで書けない値（MeshRenderer の Material の色と描き方と輪郭線と発光と反射とリム。Material ごとに、基本色の行、描き方の行（`Material の描き方 = 両面 false、アルファの使い方 Engine::AlphaMode::Opaque、切り抜きの境目 0.5f、スフィアの使い方 Engine::SphereMode::None`。既定値と同じ値でも出し、スフィアの使い方は、スフィアのテクスチャが無くても出す）、輪郭線の行（`Material の輪郭線 = 描く false、色 Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f)、太さ 1.0f、平均した法線 true`。既定値と同じ値でも出し、色の A も出す）、発光の行（`Material の発光 = 強さ 0.0f、マスク Engine::EmissionMask::None`。既定値と同じ値でも出し、マスクは、基本色のテクスチャが無くても出す）、反射の行（`Material の反射 = 描く false、色 Engine::Vector3(1.0f, 1.0f, 1.0f)、強さ 30.0f、やわらかさ 0.0f`）、リムの行（`Material のリム = 描く false、色 Engine::Vector3(1.0f, 1.0f, 1.0f)、鋭さ 3.0f、やわらかさ 0.5f`。反射の行とリムの行は、印が off でも全部の値を出す）の 6 行。Material が 2 つ以上なら、インスペクターで選んだ番号によらず、番号ごとに 6 行（`Material 1（Nose）の基本色 = Engine::Vector4(...)`、`Material 1（Nose）の描き方 = ...`、`Material 1（Nose）の輪郭線 = ...`、`Material 1（Nose）の発光 = ...`、`Material 1（Nose）の反射 = ...`、`Material 1（Nose）のリム = ...`。欠けた番号は `Material 3（X）なし（Material 0 で描く）` の 1 行）。Material のテクスチャと、インスペクターの Mesh の行（頂点と三角形の数）はコピーしない（テクスチャと Mesh は、Scene を組み立てるコードの側で読むため））、Animator の骨のポーズ（休みの姿勢と違う骨だけを、1 本 1 行で、`if (const std::optional<std::uint32_t> bone = animator.TryGetBoneIndex("右腕")) { animator.SetBoneRotation(*bone, Engine::Quaternion::FromEuler(...)); }` の形の文にする。貼るときは、行の頭の `// Engine::Animator: ` を外し、`animator` を、組み立てたコードの Animator の参照の名前にする。名前で引けない骨（同じ名前の骨が前にあるなど）は番号で呼ぶ。全部の骨が休みの姿勢なら、そのことの 1 行。モーションを付けている Animator は、貼れば効く `SetMotionLooping` と `SetMotionSpeed` の行、その瞬間の `SetMotionFrame` と `PlayMotion` か `PauseMotion` の行、モーションのパスと付け方（`animator.SetMotion(GetServices().GetAssetManager().LoadMotion("..."))`）のコメントも出す。モーションが動かす骨は、貼っても次のフレームでモーションの値に置き直されるので、骨の文に出さず、その本数を 1 行で書く。off の IK の骨は、骨の文とは別に、`if (const std::optional<std::uint32_t> bone = animator.TryGetBoneIndex("左足ＩＫ")) { animator.SetIkEnabled(*bone, false); }` の形の文にする（ポーズが休みの姿勢でも、モーションの骨のキーで動く骨でも出す。IK の on/off は骨のキーでは決まらないため。モーションの表示/IK の節が on/off を決める IK の骨は、貼っても次のフレームでモーションの値に置き直されるので出さず、その本数を 1 行で書く）。モーフの表を渡した Animator は、IK の行の後に、重みが 0 でないモーフを 1 つ 1 行で、`if (const std::optional<std::uint32_t> morph = animator.TryGetMorphIndex("青白い")) { animator.SetMorphWeight(*morph, 0.5f); }` の形の文にする（名前で引けないモーフは番号で呼ぶ。全部 0 なら、そのことの 1 行。モーションが動かすモーフは、貼っても次のフレームでモーションの値に置き直されるので出さず、その数を 1 行で書く。材質モーフが効いている材質があれば、その数と、MeshRenderer のコピーの色がモーフを当てた後の値であることを 1 行で書く））と、`BuildDebugCode` を書いていない Component（`Source/Game/Components/` の Spinner など）の欄の値（`// <型の名前>: <メンバの名前> = <リテラル>` の形）。コンストラクタの引数や定数に、手で写す
- 同じ型の 2 つ目から先の Component は、`GetComponent` が 1 つ目しか指せないので、呼び出しの行をコメントにする（`<変数名>.GetComponent<型の名前>()` の部分を、付けたときの参照の名前に置き換えて `//` を外せば使える）。`OnStart` の前のものと、取り除く予約をしたものは、理由の 1 行だけになる。実行中に足した Component の行は、貼ると `GetComponent` のアサートで止まる
- セッターを持つ Game の Component は、`BuildDebugCode` を書くと、貼れば効く行にできる（書き方は GameDevHub の `Projects/DirectX11_Framework/architecture.md` の「Game 側から見た使い方」）
- NaN と無限大の値の式を貼るには、`<limits>` の include が要る

## 設計と規約

- 設計（レイヤー、各クラスの責任、1 フレームの流れ）: GameDevHub の `Projects/DirectX11_Framework/architecture.md`
- このフレームワーク固有の規約（名前空間、マクロの接頭辞など）: GameDevHub の `Projects/DirectX11_Framework/project-rules.md`
- C++ / DirectX11 の共通の規約: GameDevHub の `Knowledge/Cpp/`、`Knowledge/DirectX11/`、`Knowledge/Platform/`、`Knowledge/Engine/`

## 必要な環境

- Visual Studio 2026（MSVC、C++20）。書式の整形には付属の clang-format 22 を使う（`.clang-format`）
- Windows SDK（Direct3D 11、シェーダーモデル 5.0 の fxc）
- Debug 構成のデバッグ表示は、Windows のメイリオ（フォントのフォルダの `meiryo.ttc`）を使う。フォントはリポジトリに入れていない。読めないときは、ImGui の既定のフォントにして英語で出す
- 画面の字の字体（`AssetManager::LoadFont`）は、Windows のシステムのフォントを DirectWrite で開く（フォントはリポジトリに入れていない）。その字体が無い PC（日本語の追加の字体を入れていない Windows など）では、LoadFont が Error を出して nullptr を返し、その字体の字は出ない

## Hub のモジュール

GameDevHub のモジュールを、フォルダごと `External/Hub/<Layer>/<Module>/` にコピーして使う（HUB-USE-001）。どの Hub のコミットから取り込んだかは `HUB_LOCK.json` にある。コピーは直接直さない。直すときは GameDevHub で直して取り込み直すか、HUB-USE-002 の手順で GameDevHub に戻す。

| モジュール | 版 | 置き場所 | 使い方 |
|---|---|---|---|
| engine-math | 0.1.0 | `External/Hub/Engine/Math/` | Vector2/3/4、Quaternion、Matrix（名前空間 `hub`）。フレームワークと Game のコードは、`Source/Engine/Utility/Math/` の別名（`Engine::Vector3`、`Engine::Math::ToRadians` など）から使う |

モジュールは、.vcxproj の `<ImportGroup Label="Shared">` で `.vcxitems` を取り込み、ソリューションにも共有プロジェクトとして載せる。include の起点（`External/`）は `.vcxitems` が足す。

## 外部のライブラリ

Hub の外で作られたライブラリは、ビルドに要るファイルとライセンスの文書だけを `Source/ThirdParty/<ライブラリ>/` に、手を加えずに置く（FW-LIB-001）。直さない。版を上げるときは、新しい版の同じファイルで入れ替え、入れ替えだけのコミットにする。

| ライブラリ | 版 | 置き場所 | ライセンス | 入手元 | 使い方 |
|---|---|---|---|---|---|
| Dear ImGui | 1.92.9b（docking） | `Source/ThirdParty/imgui/` | MIT（同じフォルダの `LICENSE.txt`） | ocornut/imgui のタグ `v1.92.9b-docking` | Debug 構成のデバッグ表示（DebugImGuiSystem、ImGuiPass）。Release ではビルドしない |
| Jolt Physics | 5.6.0 | `Source/ThirdParty/JoltPhysics/` | MIT（同じフォルダの `LICENSE`） | jrouwe/JoltPhysics のタグ `v5.6.0` | キャラクターの揺れもの（PMX の剛体とジョイント。「モデル（PMX）」の「揺れもの」）に使う。ゲームの物理（PhysicsSystem、Rigidbody、Collider）は自作のままで、Jolt を使わない |

Dear ImGui から取り込んだファイル:

- 配布元のルートから: `imgui.cpp`、`imgui.h`、`imgui_demo.cpp`、`imgui_draw.cpp`、`imgui_internal.h`、`imgui_tables.cpp`、`imgui_widgets.cpp`、`imconfig.h`、`imstb_rectpack.h`、`imstb_textedit.h`、`imstb_truetype.h`、`LICENSE.txt`
- 配布元の `backends/` から: `imgui_impl_win32.cpp`、`imgui_impl_win32.h`、`imgui_impl_dx11.cpp`、`imgui_impl_dx11.h`。バックエンドの `#include "imgui.h"` が通るように、`imgui.h` と同じフォルダに置いた（include の起点は `Source/` のままにする）
- 設定は `imconfig.h` を直さずに、`Directory.Build.props` のマクロで変える（今は `IMGUI_DISABLE_OBSOLETE_FUNCTIONS` だけ）

Jolt Physics から取り込んだファイル:

- 配布元のルートの `LICENSE` と、`Jolt/` のうちビルドに要る .cpp、.h、.inl だけ（`LICENSE` を入れて 448 ファイル。.cpp 130、.h 303、.inl 14、`LICENSE` 1）。フォルダの形は配布元のまま（`Source/ThirdParty/JoltPhysics/Jolt/...`）。タグ `v5.6.0` のコミットは `e77f175595e64cb44218cc9d9d56fc365ad0e36a`
- 選び方: `Jolt/Jolt.cmake` の、いつもビルドする一覧（`JOLT_PHYSICS_SRC_FILES` の最初の `set`）の .cpp、.h、.inl。それに、一覧のファイルが `#include` するのに一覧に無い `Jolt/Shaders/HairStructs.h` と `Jolt/Shaders/ShaderCore.h` を足した
- 置かなかった物: 付けない設定のときだけ要るファイル（`Jolt.cmake` の `if` の中の一覧。ObjectStream の読み書きの .cpp とヘッダー、`Jolt/Compute/` の計算の後ろ盾（DX12、Vulkan、Metal、CPU）、`Jolt/Shaders/` のシェーダー（.hlsl）とその残りのファイル）、`Jolt.cmake`、`Jolt.natvis`、図の `TaperedCapsuleShape.gliffy`。配布元の `Jolt/` の外（`Build/`、`Docs/`、`Samples/`、`UnitTests/` など）も置かない
- `.vcxproj` には .cpp だけを 1 つずつ書く（フィルターは `Source\ThirdParty\JoltPhysics`）。ヘッダーは書かない（include の起点から見つかり、ビルドには要らない）
- 設定は Jolt のファイルを直さずに、`Directory.Build.props` のマクロで変える（「ビルドの設定」）

## ビルドの設定

共通の設定は `Directory.Build.props` にある（C++20、/W4、/utf-8、Unicode、NOMINMAX）。`.vcxproj` には同じ設定を書かない。ビルドの出力は `Build/` に集める。

- デバッグ機能を組み込むかは、`Directory.Build.props` の `EngineDebugTools`（Debug 構成で true）の 1 か所で決める。true のときだけ `ENGINE_DEBUG_TOOLS=1` を定義し、ImGui の .cpp をビルドする（`Directory.Build.targets`）
- `Source/ThirdParty/` の .cpp は警告を出さない（TurnOffAllWarnings。CPP-BLD-002）。私たちのコードは /W4 のまま（CI では /WX）
- Windows SDK の lib は、その関数を呼ぶ .cpp の `#pragma comment(lib, ...)` でリンクし、`.vcxproj` と `Directory.Build.props` には書かない（FW の .cpp だけを入れて別の exe を作っても、リンクが付いてくる）。VS の既定の lib（`%(AdditionalDependencies)` で入る `ole32.lib`、`shell32.lib`、`uuid.lib` など。例: `ImageLoader.cpp` の `CoCreateInstance`、`DebugImGuiSystem.cpp` の `SHGetKnownFolderPath`）は書かない。`Source/ThirdParty/` の中の pragma はそのままにする。私たちの .cpp がどの lib をリンクしているかは `git grep -n "pragma comment(lib" -- Source ':!Source/ThirdParty'` で探す
- Jolt Physics の設定（`Directory.Build.props` と `Directory.Build.targets`）
  - include の起点に `Source/ThirdParty/JoltPhysics` を足す（Jolt は自分のヘッダーを `<Jolt/...>` で include する）。私たちのコードは、ほかと同じく `Source/` から `"ThirdParty/JoltPhysics/Jolt/Jolt.h"` と書く（CPP-HDR-003）
  - JPH_ の定義は `Directory.Build.props` の 1 か所に置き、全部の .cpp に付ける。定義は型の形を変えるので、Jolt の .cpp と、Jolt を include する私たちの .cpp で食い違うと、リンクの誤りか起動時の止まりになるため（Jolt の `VerifyJoltVersionID()` で食い違いを確かめられる）。全部の構成で `JPH_OBJECT_LAYER_BITS=32`（PMX の剛体の 16 のグループと 16 のマスクを、1 つの層の値に詰める）。Debug 構成だけ `JPH_ENABLE_ASSERTS`（`EngineDebugTools` が true の構成。ENGINE_ASSERT が効く構成と同じ）。`JPH_DEBUG_RENDERER`、`JPH_PROFILE_ENABLED`、`JPH_FLOATING_POINT_EXCEPTIONS_ENABLED`、`JPH_OBJECT_STREAM`、`JPH_DOUBLE_PRECISION`、`JPH_CROSS_PLATFORM_DETERMINISTIC` は付けない。CPU の命令の設定（/arch）も足さない（x64 の既定の SSE2 のまま）
  - Jolt の .obj は、1 つのフォルダ（`Build/Intermediate/DirectX11_Framework/x64/<構成>/ThirdParty/JoltPhysics/`）にまとめる（`Directory.Build.targets` の `ObjectFileName`）。中間のフォルダは平らなので、そのままだと Jolt の `Physics/PhysicsSystem.cpp` と私たちの `Scene/Physics/PhysicsSystem.cpp` の .obj がぶつかるため。Jolt のフォルダごとに分けないのは、MSBuild が `ObjectFileName` の値ごとに分けてコンパイラーを呼び、並べてコンパイルするのがその中だけになるため
  - Jolt の .cpp だけ、4 つずつ並べてコンパイルする（/MP4）。ほかの .cpp は並べない（/MP なし）。4 にするのは、ビルドを 2 つ同時に回したときのメモリ不足（C1060）を避けるため
  - Debug 構成でも、Jolt の .cpp だけは最適化する（`Directory.Build.targets` で、その項目だけ /O2。/O2 と一緒に使えない /RTC1 と /ZI は、その項目だけ外して /Zi にし、Just My Code も外す）。最適化しない Jolt では、剛体 306、ジョイント 333 のモデルの揺れものが、60 Hz の 1 フレームに約 72 ms（解きの反復が Jolt の既定（速度 10 回、位置 2 回）のときに測った値。反復を増やした形では、さらにかかる）かかり、Debug 構成で動かすと絵がかくつくため（最適化すると、反復を増やした形で約 11 ms。どちらもポーズの計算を含む）。ランタイムの選び（/MDd）と定義（`_DEBUG`、`JPH_ENABLE_ASSERTS` など）は変えない（`_ITERATOR_DEBUG_LEVEL` と型の形を、私たちの .cpp とそろえたままにする）。Jolt の中を Debug でたどると、最適化で消えた変数が見えないことがある
  - Jolt の .cpp の警告は、ほかの `Source/ThirdParty/` と同じく出さない。そのほかの設定（C++20、準拠モード、/sdl、/utf-8、例外と RTTI）は、私たちの .cpp と同じにする（1 つの exe の中で混ぜない）
  - Jolt を include する私たちの .cpp は /W4 のまま（CI では /WX）。Jolt のヘッダーが警告を閉じるのは Jolt の名前空間の中だけなので、私たちのコードで出る警告は、私たちの側で手当てする。C4324（16 バイトにそろえる型による詰め物）は、Jolt の型（`Vec3`、`Quat`、`Mat44`、`PhysicsSystem` など）を値でメンバーに置かず、`std::unique_ptr` か `std::vector` で持つ。C4100（Jolt の仮想関数を上書きしたときの使わない引数）は `[[maybe_unused]]` を付ける（CPP-BLD-002）。上の 2 つで消えない警告が出たら、その .cpp で手当てし、理由をコメントに書く。手当ての形は、出た警告で決める（Jolt の include を `JPH_SUPPRESS_WARNING_PUSH`、`JPH_SUPPRESS_WARNINGS`、`JPH_SUPPRESS_WARNING_POP` で囲む形は、include の中で出る警告には効くが、私たちの関数の中で出る警告（コード生成の警告など）には効かない見込み。推測）
- `Source/ThirdParty/` は整形しない（`Source/ThirdParty/.clang-format` の `DisableFormat`）。保存したときに行末の空白などを変えないように、`Source/ThirdParty/.editorconfig` も置いている
- Game の資産（`Assets/` の下のファイル）は、ビルドのときに実行ファイルの隣の `Assets/`（`Build/x64/<構成>/Assets/`）に、フォルダの形のまま写す（`Directory.Build.targets` の `CopyFileToFolders`。AssetManager はそこを読む）。資産を足しても `.vcxproj` は直さない（足しただけでも、Visual Studio の F5 のビルドで写る）。説明の `*.md`（`Assets/README.md` など）は写さない。写すのは変わったファイルだけで、`Assets/` から消したファイルは出力に残る（リビルドでも消えない。要らなければ手で消す）。コミットしない `Assets/Private/` の中も、ほかの資産と同じく写る（Release も）。出力を人に渡すときは、出力の `Assets/Private/` を消す（FW-AST-001）

## ライセンス

All rights reserved。`Source/ThirdParty/` の外部のライブラリは、それぞれのライセンスに従う（「外部のライブラリ」の表）。`Assets/` の素材のうち、外から入手した物は、`Assets/README.md` の「素材の出どころ」の表のライセンスに従う。
