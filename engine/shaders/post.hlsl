cbuffer Post : register(b0) {
    float2 texel;
    float exposure;
    float bloom;
    float useCurve;
};

Texture2D source : register(t0);
Texture2D glow : register(t1);
SamplerState linearClamp : register(s0);

struct Screen {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Screen ScreenVS(uint id : SV_VertexID) {
    Screen v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2,-2) + float2(-1,1), 0, 1);
    return v;
}

float4 Extract(Screen v) : SV_Target {
    float3 bright = 0;
    [unroll] for (int y = -1; y <= 1; y += 2) {
        [unroll] for (int x = -1; x <= 1; x += 2) {
            float3 c = source.Sample(linearClamp, v.uv + float2(x,y)*texel).rgb;
            float peak = max(c.r, max(c.g,c.b));
            bright += min(c, 6) * saturate((peak - 1.0) / max(peak, 0.001));
        }
    }
    return float4(bright * 0.25, 1);
}

float4 Blur(Screen v) : SV_Target {
    float3 c = source.Sample(linearClamp, v.uv).rgb * 0.227027;
    [unroll] for (int sign = -1; sign <= 1; sign += 2) {
        c += source.Sample(linearClamp, v.uv + sign * 1.384615 * texel).rgb * 0.316216;
        c += source.Sample(linearClamp, v.uv + sign * 3.230769 * texel).rgb * 0.070270;
    }
    return float4(c,1);
}

float4 Composite(Screen v) : SV_Target {
    float3 c = source.Sample(linearClamp, v.uv).rgb;
    c = max(0, (c + bloom * glow.Sample(linearClamp, v.uv).rgb) * exp2(exposure));
    // ACES-style fitted curve, followed by an explicit sRGB transfer to the UNORM swap chain.
    if (useCurve > 0) c = c * (2.51*c + 0.03) / (c * (2.43*c + 0.59) + 0.14);
    c = saturate(c);
    c = lerp(12.92*c, 1.055*pow(c, 1.0/2.4) - 0.055, step(0.0031308, c));
    return float4(c,1);
}
