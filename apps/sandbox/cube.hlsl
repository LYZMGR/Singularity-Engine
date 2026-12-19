cbuffer Frame : register(b0) {
    row_major float4x4 transform;
    row_major float4x4 world;
    float4 eye;
    float4 viewport;
};

struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 color : COLOR;
    float2 uv : TEXCOORD0;
};

struct Surface {
    float4 clip : SV_Position;
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 color : COLOR;
    float2 uv : TEXCOORD0;
};

Surface CubeVS(Vertex input) {
    Surface output;
    output.clip = mul(float4(input.position, 1), transform);
    output.position = mul(float4(input.position, 1), world).xyz;
    output.normal = mul(input.normal, (float3x3)world);
    output.color = input.color;
    output.uv = input.uv;
    return output;
}

float4 CubePS(Surface input) : SV_Target {
    float3 n = normalize(input.normal);
    float3 view = normalize(eye.xyz - input.position);
    float3 key = normalize(float3(-3, 5, -4) - input.position);
    float3 fill = normalize(float3(4, 2, 1) - input.position);
    float diffuse = 0.62 + 0.29 * saturate(dot(n, key)) + 0.13 * saturate(dot(n, fill));
    float3 color = input.color * (diffuse + 0.16 * input.position.y - 0.04 * input.position.x);
    float3 reflection = reflect(-view, n);
    float rim = pow(1 - saturate(dot(view, n)), 3);
    color += 0.42 * pow(saturate(dot(reflection, key)), 16);
    color += float3(0.35, 0.39, 0.52) * rim;
    color += 0.14 * smoothstep(0.4, 1.0, reflection.y);
    color += float3(0.14, 0.09, 0.19) * pow(saturate(dot(reflection, fill)), 8);

    // An inset contour follows each face and makes its perspective easier to read.
    float2 q = abs(input.uv) - 0.78;
    float d = length(max(q, 0)) + min(max(q.x, q.y), 0) - 0.08;
    float aa = max(fwidth(d), 0.0001);
    color = lerp(color, 1.0, 0.32 * (1 - smoothstep(0, aa, abs(d))));
    return float4(color, 1);
}

float4 BackgroundVS(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * 2 - 1, 0.99999, 1);
}

float4 BackgroundPS(float4 clip : SV_Position) : SV_Target {
    float2 p = (clip.xy - viewport.xy * 0.5) / viewport.z;
    float2 glow = p - float2(-0.1, -0.14);
    float3 color = float3(0.018, 0.027, 0.060);
    color += float3(0.085, 0.145, 0.22) * exp(-3.3 * dot(glow, glow));
    float2 shadow = (p - float2(0, 0.39)) * float2(4.2, 25);
    color *= 1.0 - 0.72 * exp(-dot(shadow, shadow));
    return float4(color, 1);
}
