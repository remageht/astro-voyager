#version 330 core
// PBR-lite warp-ship hull: GGX/Smith/Schlick direct key light driven by the
// scene's dominant source (station star/disk), cool anti-key rim, and sky
// IBL (mip-filtered local cubemap): ambient diffuse + roughness-blurred
// reflections. Base colors stay display-referred; decode to linear here.
// Output is linear HDR (ACES + bloom live in the composite).
//
// Two shading paths:
//   u_TexOn == 1 — Model hull (style 3): albedo / tangent-space normal /
//     roughness / metallic come from the Tripo PBR set baked to BMP by
//     tools/fbx_ship_export.mjs. Panel detailing lives in those maps.
//   u_TexOn == 0 — procedural parts: flat u_BaseColor + procedural panel
//     seams on the metal hull (S7).
in vec3 v_Normal;
in vec3 v_WorldPos;
in vec3 v_PartPos;
in vec3 v_ObjPos;   // ship-space позиция: скин Ring Ship
in vec2 v_UV;
out vec4 FragColor;
uniform vec3 u_CamPos;
uniform vec3 u_BaseColor;
uniform vec3 u_KeyDir;    // surface -> dominant scene light
uniform vec3 u_KeyColor;  // color * intensity
uniform float u_Metal;
uniform float u_Rough;
uniform vec3 u_Emissive;  // линейное HDR-свечение (сопла, навогни, кабина)
uniform samplerCube u_Env;
uniform float u_EnvMaxLod;
uniform float u_ReflK;  // v3.6.0: 0 = зеркальные отражения выключены (настройки)
uniform int u_TexOn;    // 1 = PBR-набор стиля Model подключён
uniform int u_EmissiveOn;  // 1 = есть emissive-карта стиля Model (юнит 5)
uniform int u_SkinOn;   // 1 = панельный скин Ring Ship (стиль 1)
uniform mat4 u_ShipInv; // inverse(ship world) — скин живёт в пространстве корабля
uniform sampler2D u_SkinAlbedo;  // тайловый скин Ring Ship (albedo)
uniform sampler2D u_SkinRough;   // он же, roughness
uniform sampler2D u_Albedo;
uniform sampler2D u_NormalTex;
uniform sampler2D u_RoughTex;
uniform sampler2D u_MetalTex;
uniform sampler2D u_EmissiveTex;  // запечённые наклейки/окна/кольцевой неон
uniform vec3 u_HullTint;          // v3.11.0: базовый оттенок корпуса (1,1,1 по умолчанию)
uniform vec3 u_AccentTint;        // v3.11.0: оттенок акцентной ливреи (1,1,1 по умолчанию)
uniform vec3 u_EmissiveTint;      // v3.11.0: оттенок плазменного свечения (1,1,1 по умолчанию)
uniform float u_StationPbr;       // 1 = orbital station PBR lighting
uniform float u_ContactGround;     // local-height AO for surface infrastructure
uniform float u_HullWear;         // v4.0.0: -1 off; 0 = restored; 1 = battered OBJ hull
uniform float u_EntryPlasma;      // v5.1.0: atmospheric re-entry bow-shock plasma glow (0..1)
uniform float u_RimFill;          // optional cool cosmic rim fill on textured PBR hulls (0 = off)
uniform int u_RenderMode;         // 0=PBR, 1=Clay, 2=Normals RGB, 3=Wireframe

const float kPi = 3.14159265;

float dGGX(float NoH, float a) {
  float a2 = a * a;
  float d = NoH * NoH * (a2 - 1.0) + 1.0;
  return a2 / (kPi * d * d + 1e-7);
}
float vSmith(float NoV, float NoL, float a) {
  float a2 = a * a;
  float lv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
  float ll = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
  return 0.5 / max(lv + ll, 1e-5);
}
vec3 fSchlick(float u, vec3 f0) { return f0 + (1.0 - f0) * pow(1.0 - u, 5.0); }

void main() {
  vec3 n = normalize(v_Normal);
  vec3 V = normalize(u_CamPos - v_WorldPos);

  if (u_StationPbr > 0.5) {
    if (u_TexOn == 1) {
      vec3 nmap = textureLod(u_NormalTex, v_UV, 0.0).xyz * 2.0 - 1.0;
      vec3 dp1 = dFdx(v_WorldPos), dp2 = dFdy(v_WorldPos);
      vec2 uv1 = dFdx(v_UV), uv2 = dFdy(v_UV);
      vec3 a = cross(dp2, n), b = cross(n, dp1);
      vec3 T = a * uv1.x + b * uv2.x;
      vec3 B = a * uv1.y + b * uv2.y;
      float scale = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
      n = normalize(T * (scale * nmap.x) + B * (scale * nmap.y) + n * nmap.z);
    }
    if (u_RenderMode == 2) {
      FragColor = vec4(n * 0.5 + 0.5, 1.0);
      return;
    }
    vec3 L = normalize(u_KeyDir);
    float NoL = max(dot(n, L), 0.0);
    vec3 earthDir = normalize(vec3(-0.2, -0.9, 0.3));
    float earthNoL = max(dot(n, earthDir), 0.0);

    vec3 baseAlb;
    float rough;
    if (u_TexOn == 1) {
      vec3 texCol = textureLod(u_Albedo, v_UV, 0.0).rgb;
      vec3 albDecoded = pow(max(texCol, vec3(0.0)), vec3(1.5));
      baseAlb = mix(vec3(0.36), albDecoded, 0.72) * u_HullTint;
      rough = clamp(textureLod(u_RoughTex, v_UV, 0.0).r, 0.05, 1.0);
    } else {
      baseAlb = pow(max(u_BaseColor, vec3(0.0)), vec3(1.2)) * u_HullTint;
      rough = clamp(u_Rough, 0.05, 1.0);
    }

    vec3 sunLight = (u_TexOn == 1) ? vec3(1.0, 0.96, 0.90) * (0.225 * NoL)
                                    : vec3(1.0, 0.96, 0.90) * (0.80 * NoL);
    vec3 earthBounce = (u_TexOn == 1) ? vec3(0.22, 0.55, 0.95) * (0.11 * earthNoL)
                                      : vec3(0.40, 0.65, 0.90) * (0.30 * earthNoL);
    vec3 ambientGI = (u_TexOn == 1) ? vec3(0.09, 0.09, 0.11)
                                    : vec3(0.28, 0.30, 0.34);

    vec3 H = normalize(L + V);
    float NoH = max(dot(n, H), 0.0);
    float specPower = mix(50.0, 8.0, rough);
    float spec = pow(NoH, specPower) * (0.35 * (1.0 - rough * 0.7));

    vec3 col = baseAlb * (sunLight + earthBounce + ambientGI) + spec * vec3(1.0, 0.96, 0.90);
    if (u_EmissiveOn == 1) {
      vec3 emMap = pow(textureLod(u_EmissiveTex, v_UV, 0.0).rgb, vec3(2.2)) * u_EmissiveTint;
      col += emMap;
    }
    col += u_Emissive * u_EmissiveTint;
    if (u_ContactGround > 0.5) {
      float contact = smoothstep(0.0, 0.28, max(v_ObjPos.z, 0.0));
      col *= mix(0.52, 1.0, contact);
    }
    FragColor = vec4(col, 1.0);
    return;
  }

  vec3 geomN = n;  // rim/силуэт считают по ГЕОМЕТРИИ: нормаль-карта Model
                   // рваная (кластерные vt), rim по ней заливает корпус
  float NoV = max(dot(n, V), 1e-4);
  vec3 albedo;
  float rough;
  float metal;
  vec3 mapEm = vec3(0.0);  // emissive из карты стиля Model

  if (u_TexOn == 1) {
    // sRGB albedo -> linear; roughness/metallic maps are linear grayscale.
    // LOD 0 принудительно: vt у Model — кластерные средние, производные UV
    // скачут между кластерами, mip-фильтр вырождается в средний цвет атласа.
    albedo = pow(max(textureLod(u_Albedo, v_UV, 0.0).rgb, vec3(0.0)), vec3(2.2)) * u_HullTint;
    rough = clamp(textureLod(u_RoughTex, v_UV, 0.0).r, 0.05, 1.0);
    metal = clamp(textureLod(u_MetalTex, v_UV, 0.0).r, 0.0, 1.0);
    if (u_EmissiveOn == 1)
      mapEm = pow(textureLod(u_EmissiveTex, v_UV, 0.0).rgb, vec3(2.2)) * u_EmissiveTint;
    // Tangent-space normal without a tangent stream: build the cotangent
    // frame from screen-space derivatives of world position and uv.
    vec3 nmap = textureLod(u_NormalTex, v_UV, 0.0).xyz * 2.0 - 1.0;
    vec3 dp1 = dFdx(v_WorldPos);
    vec3 dp2 = dFdy(v_WorldPos);
    vec2 duv1 = dFdx(v_UV);
    vec2 duv2 = dFdy(v_UV);
    vec3 dp2perp = cross(dp2, n);
    vec3 dp1perp = cross(n, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float im = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
    n = normalize(T * (im * nmap.x) + B * (im * nmap.y) + n * nmap.z);
    if (u_StationPbr > 0.5) n = geomN;
    // v4.0.0: restored hull. At wear 1 the original PBR path is untouched
    // (ship_model.png stays byte-identical); at 0 the hull is a clean, freshly
    // repaired composite with crisp panel seams and no grime.
    if (u_HullWear >= 0.0) {
      float w = clamp(u_HullWear, 0.0, 1.0);
      if (w < 0.999) {
        vec3 cleanAlb = vec3(0.56, 0.62, 0.70) * u_HullTint;
        vec3 pp = (v_ObjPos + vec3(0.17, -0.11, 0.23)) * 7.0;
        vec3 g = abs(fract(pp) - 0.5);
        float seam = min(min(g.x, g.y), g.z);
        float panel = smoothstep(0.015, 0.055, seam);
        cleanAlb *= mix(0.78, 1.0, panel);
        albedo = mix(cleanAlb, albedo, w);
        rough = mix(0.20 + (1.0 - panel) * 0.10, rough, w);
        metal = mix(0.92, metal, w);
        n = normalize(mix(geomN, n, w));
      }
    }
  } else {
    albedo = pow(max(u_BaseColor, vec3(0.0)), vec3(2.2)) * u_HullTint;
    rough = clamp(u_Rough, 0.05, 1.0);
    metal = clamp(u_Metal, 0.0, 1.0);
    // S7: панельные линии и вариация плит — только металлический корпус
    // (u_Metal >= 0.85; стекло/крылья/свечения остаются гладкими). Сетка в
    // объектном пространстве части: узкие швы + лёгкий разброс тона плит.
    if (u_SkinOn == 1) {
      // === Ring Ship skin ===: тайловая текстура (tools/make_ring_skin.mjs)
      // выбирается трипланарно в пространстве КОРАБЛЯ (v_ObjPos), поэтому
      // панели, заклёпки и потёртости идут непрерывно сквозь все эллипсоиды и
      // кольца и не требуют UV (у процедурных мешей их нет). Mipmaps снимают
      // мерцание панельной сетки на дистанции.
      vec3 tp = v_ObjPos * 4.0;
      vec3 an = abs(normalize(v_Normal));
      an /= (an.x + an.y + an.z + 1e-5);
      vec3 ca = texture(u_SkinAlbedo, tp.yz).rgb * an.x +
                texture(u_SkinAlbedo, tp.xz).rgb * an.y +
                texture(u_SkinAlbedo, tp.xy).rgb * an.z;
      float cr = texture(u_SkinRough, tp.yz).r * an.x +
                 texture(u_SkinRough, tp.xz).r * an.y +
                 texture(u_SkinRough, tp.xy).r * an.z;
      albedo = pow(max(ca, vec3(0.0)), vec3(2.2)) * u_HullTint;
      rough = clamp(mix(rough, cr, 0.90), 0.08, 1.0);
      // Гарь у сопел: корма темнее и «металличнее».
      float heat = smoothstep(0.55, 1.15, v_ObjPos.z);
      albedo *= mix(1.0, 0.72, heat);
      metal = clamp(metal + 0.08 * heat, 0.0, 1.0);
      // v4.0.0: тот же restored/battered переход для процедурного fallback
      // стиля 3 (когда OBJ-файла нет). Style 1 сюда не заходит: u_HullWear -1.
      if (u_HullWear >= 0.0) {
        float w = clamp(u_HullWear, 0.0, 1.0);
        vec3 clean = vec3(0.56, 0.62, 0.70) * u_HullTint;
        float lum = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
        clean *= mix(0.78, 1.05, clamp(lum * 2.0, 0.0, 1.0));
        vec3 worn = albedo * mix(1.0, 0.55, w);
        albedo = mix(clean, worn, w);
        rough = mix(0.22, clamp(rough + 0.10 * w, 0.05, 1.0), w);
        metal = mix(0.90, metal, w);
      }
    } else if (metal >= 0.85) {
      vec3 pp = (v_PartPos + vec3(0.13, -0.07, 0.21)) * 5.0;
      vec3 g = abs(fract(pp) - 0.5);
      float seam = min(min(g.x, g.y), g.z);
      float panel = smoothstep(0.02, 0.06, seam);
      float cell = dot(floor(pp), vec3(12.9898, 78.233, 37.719));
      float h = fract(sin(cell) * 43758.5453);
      albedo *= mix(0.80, 1.0, panel) * (0.95 + 0.09 * h);
      rough = clamp(rough + (1.0 - panel) * 0.12, 0.05, 1.0);
    }
    // v4.0.0: без тяжёлого набора ассетов (portable exe) скин не грузится,
    // поэтому style 3 fallback всё равно должен показывать износ корпуса.
    if (u_HullWear >= 0.0 && u_SkinOn != 1) {
      float w = clamp(u_HullWear, 0.0, 1.0);
      albedo = mix(albedo * 1.15, albedo * mix(1.0, 0.55, w), w);
      rough = mix(clamp(rough * 0.65, 0.08, 1.0),
                  clamp(rough + 0.10 * w, 0.05, 1.0), w);
      metal = mix(clamp(metal + 0.06, 0.0, 1.0), metal, w);
    }
  }

  if (u_RenderMode == 2) {
    FragColor = vec4(n * 0.5 + 0.5, 1.0);
    return;
  }

  vec3 f0 = mix(vec3(0.04), albedo, metal);
  vec3 kd = (vec3(1.0) - f0) * (1.0 - metal);

  // Key light.
  vec3 L = normalize(u_KeyDir);
  float NoL = max(dot(n, L), 0.0);
  vec3 H = normalize(L + V);
  float NoH = max(dot(n, H), 0.0);
  float VoH = max(dot(V, H), 0.0);
  vec3 spec = fSchlick(VoH, f0) * dGGX(NoH, rough) * vSmith(NoV, NoL, rough);
  vec3 col = (kd * albedo / kPi + spec) * u_KeyColor * NoL;

  // Cool rim from the anti-key direction — silhouette readability.
  if (u_TexOn != 1 || u_RimFill > 0.001) {
    vec3 rimDir = normalize(-L + vec3(0.0, 0.45, 0.0));
    float rimNoL = max(dot(geomN, rimDir), 0.0);
    if (u_TexOn != 1) {
      float rimFres = pow(1.0 - max(dot(geomN, V), 1e-4), 3.0);
      col += vec3(0.45, 0.62, 0.95) * rimFres * (0.30 + 0.22 * rimNoL);
    } else {
      float rimFres = pow(1.0 - max(dot(geomN, V), 1e-4), 3.6);
      col += vec3(0.36, 0.58, 0.96) * rimFres * (0.28 + 0.52 * rimNoL) * u_RimFill;
    }
  }

  // Sky IBL: diffuse from the coarsest mip, reflections by roughness lod.
  vec3 R = reflect(-V, n);
  vec3 envSpec = textureLod(u_Env, R, rough * u_EnvMaxLod).rgb;
  vec3 envDiff = textureLod(u_Env, n, u_EnvMaxLod).rgb;
  vec3 fEnv = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - NoV, 5.0);
  col += envDiff * albedo * kd * 2.6;  // ambient gain: sky is dim HDR
  col += envSpec * fEnv * (1.0 - 0.55 * rough) * u_ReflK;
  col += u_Emissive * u_EmissiveTint + mapEm;  // S5/S8: сопла, навогни, кабина + Model эмиссив
  // v5.1.0: External 3rd-person atmospheric re-entry bow-shock plasma sheath
  if (u_EntryPlasma > 0.005) {
    vec3 objN = normalize(mat3(u_ShipInv) * geomN);
    float bowFace = clamp(dot(objN, vec3(0.0, 0.0, -1.0)), 0.0, 1.0);
    float noseGrad = smoothstep(0.65, -1.10, v_ObjPos.z);
    float streakWave = 0.65 + 0.35 * sin(v_ObjPos.z * 18.0 + (v_ObjPos.x + v_ObjPos.y) * 9.0);
    float sheath = clamp((bowFace * 0.75 + 0.25) * noseGrad * streakWave * u_EntryPlasma, 0.0, 1.35);
    vec3 plasmaGlow = mix(vec3(1.0, 0.34, 0.06), vec3(1.0, 0.88, 0.68), pow(bowFace * noseGrad, 1.8));
    col += plasmaGlow * sheath * 2.2;
  }
  FragColor = vec4(col, 1.0);
}
