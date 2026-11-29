#version 330 core

in vec2 v_TexCoord;
out vec4 fragColor;

uniform sampler2D u_BgTex;
uniform sampler2D u_DiskVideo;
uniform sampler2D u_DiskMask;
uniform sampler2D u_MotionMask;
uniform int u_HasDiskVideo;
uniform int u_AnimateDisk;
uniform int u_ScenicMode;
uniform float u_Time;
uniform vec2 u_Res;
uniform float u_BgAspect;
uniform float u_DimFactor;
uniform int u_WorkshopStudio;
// Реакция фона на наведение/фокус пунктов главного меню.
uniform float u_Hover;
uniform int u_HoverKind;  // 0=none, 1=primary, 2=nav, 3=exit


void main() {
  float aspect = u_Res.x / max(u_Res.y, 1.0);

  if (u_WorkshopStudio != 0) {
    vec2 p = v_TexCoord - vec2(0.5, 0.5);
    p.x *= aspect;
    float dist = length(p);
    // Высокотехнологичный тёмный студийный фон мастерской (Dark Studio Showroom):
    // Мягкий рассеянный лазурно-серый световой купол по центру (#0b1420),
    // плавное угасание к глубокому обсидиановому тону (#020407) на периферии.
    vec3 studioCenter = vec3(0.042, 0.078, 0.125);
    vec3 studioEdge   = vec3(0.009, 0.015, 0.027);
    vec3 studioCol = mix(studioCenter, studioEdge, smoothstep(0.12, 0.95, dist));
    vec2 edge = v_TexCoord * 2.0 - 1.0;
    studioCol *= (1.0 - 0.28 * dot(edge, edge));
    fragColor = vec4(studioCol, 1.0);
    return;
  }
  vec2 screenUv = vec2(v_TexCoord.x, 1.0 - v_TexCoord.y);
  vec2 coverScale = vec2(min(aspect / u_BgAspect, 1.0),
                         min(u_BgAspect / aspect, 1.0));
  vec2 imageUv = (screenUv - 0.5) * coverScale + 0.5;
  float hoverClamp = clamp(u_Hover, 0.0, 1.0);
  if (hoverClamp > 0.001) {
    // Лёгкий параллакс применяем ДО выборки диска/масок, чтобы живая анимация не срывалась.
    imageUv = clamp(imageUv + vec2(0.005 * hoverClamp, -0.0018 * hoverClamp), 0.0, 1.0);
  }
  vec3 color = texture(u_BgTex, imageUv).rgb;
  float diskMask = texture(u_DiskMask, imageUv).r;

  if (u_AnimateDisk != 0 && diskMask > 0.0) {
    if (u_HasDiskVideo != 0) {
      color = mix(color, texture(u_DiskVideo, imageUv).rgb, diskMask);
    } else {
      vec2 delta = (imageUv - vec2(0.645, 0.48)) * vec2(u_BgAspect, 1.0);
      float radius = length(delta);
      float angle = atan(delta.y, delta.x);
      float timePhase = mod(u_Time, 24.0) * (6.28318530718 / 24.0);
      float flowPhase = angle * 5.0 + radius * 32.0 - timePhase * 4.0;
      float plasma = pow(0.5 + 0.5 * sin(flowPhase), 1.8);
      color *= 1.0 + (plasma - 0.45) * 0.10 * diskMask;
      color += vec3(1.0, 0.56, 0.20) * (0.04 * plasma * diskMask);
    }
  }

  if (u_ScenicMode > 0) {
    float motionMask = texture(u_MotionMask, imageUv).r;
    if (motionMask > 0.0) {
      vec2 p = imageUv * vec2(u_BgAspect, 1.0);
      float t = mod(u_Time, 24.0) * (6.28318530718 / 24.0);
      float phase;
      if (u_ScenicMode == 2) {
        phase = p.y * 10.0 - t * 2.0;
      } else if (u_ScenicMode == 3) {
        vec2 d = p - vec2(0.687 * u_BgAspect, 0.459);
        phase = atan(d.y, d.x) * 3.0 + length(d) * 14.0 - t * 2.0;
      } else if (u_ScenicMode == 4) {
        vec2 d = p - vec2(0.631 * u_BgAspect, 0.352);
        phase = atan(d.y, d.x) * 4.0 + length(d) * 10.0 - t * 2.0;
      } else {
        phase = p.x * 8.0 + p.y * 5.0 - t * 2.0;
      }
      float flow = 0.5 + 0.325 * sin(phase) + 0.175 * sin(phase * 0.5 + 1.3);
      color *= 1.0 + (flow - 0.5) * 0.09 * motionMask;
    }
  }

  // Подсветка шва рейла при наведении (без перезаписи анимированного видео).
  if (hoverClamp > 0.001) {
    float seam = exp(-pow((screenUv.x - 0.34) * 4.5, 2.0));
    vec3 tint = u_HoverKind == 3 ? vec3(0.20, 0.045, 0.035)
              : (u_HoverKind == 1 ? vec3(0.035, 0.11, 0.15)
                                  : vec3(0.022, 0.055, 0.08));
    color += tint * hoverClamp * seam;
    color *= 1.0 + 0.035 * hoverClamp * seam;
  }

  vec2 edge = v_TexCoord * 2.0 - 1.0;
  float dim = (u_DimFactor > 0.0) ? u_DimFactor : 1.0;
  dim *= 1.0 - 0.035 * hoverClamp;
  fragColor = vec4(color * (1.0 - 0.18 * dot(edge, edge)) * dim, 1.0);
}
