cbuffer Frame : register(b0) {
    row_major float4x4 world;
    row_major float4x4 viewProjection;
    row_major float4x4 lightProjection;
    float4 eye;
    float4 key;                    // Direction to light and intensity
    float4 viewport;               // Width, height, shorter axis, inverse shadow size
    float2 overrides;              // Metallic, roughness. Negative uses the source material.
};

cbuffer Surface : register(b1) {
    float4 baseMetal;
    float4 emissionRough;
    float2 normalAndAO;
};
Texture2D baseMap : register(t0);
Texture2D mrMap : register(t1);
Texture2D normalMap : register(t2);
Texture2D occlusionMap : register(t3);
Texture2D emissionMap : register(t4);
Texture2D<float> shadowMap : register(t5);
SamplerState materialSampler : register(s0);
SamplerComparisonState shadowSampler : register(s1);

struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD;
    float3 color : COLOR;
};

struct Fragment {
    float4 clip : SV_Position;
    centroid float3 position : POSITION;
    centroid float3 normal : NORMAL;
    centroid float2 uv : TEXCOORD;
    centroid float3 color : COLOR;
};

float4 ShadowVS(Vertex v) : SV_Position {
    return mul(mul(float4(v.position, 1), world), lightProjection);
}

Fragment ModelVS(Vertex v) {
    Fragment o;
    float4 p = mul(float4(v.position, 1), world);
    o.position = p.xyz;
    o.clip = mul(p, viewProjection);
    o.normal = mul(v.normal, (float3x3)world);
    o.uv = v.uv;
    o.color = v.color;
    return o;
}

float visibility(float3 p, float3 n) {
    float3 q = mul(float4(p + n*0.0014, 1), lightProjection).xyz;
    float2 uv = q.xy * float2(0.5, -0.5) + 0.5;
    float result = 0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            result += shadowMap.SampleCmpLevelZero(shadowSampler, uv + float2(x,y)*viewport.w, q.z - 0.00012);
        }
    }
    return result / 9;
}

float3 surfaceNormal(Fragment f, float3 n) {
    // Solve dp = T du + B dv. Re-orthogonalize against the smooth normal.
    float3 px = ddx(f.position), py = ddy(f.position);
    float2 tx = ddx(f.uv), ty = ddy(f.uv);
    float orientation = sign(tx.x*ty.y - tx.y*ty.x);
    float3 t = (px*ty.y - py*tx.y)*orientation;
    t -= n*dot(t,n);
    t *= rsqrt(max(1e-30, dot(t,t)));
    float3 b = cross(n,t);
    b *= sign(dot(b, py*tx.x - px*ty.x))*orientation;
    float3 m = normalMap.Sample(materialSampler, f.uv).xyz * 2 - 1;
    return normalize(n*max(m.z, 0.001) + normalAndAO.x * (t*m.x + b*m.y));
}

float3 fresnel(float3 f0, float cosine) {
    return f0 + (1 - f0)*pow(1 - saturate(cosine), 5);
}

// Cook-Torrance with GGX distribution and height-correlated Smith visibility.
float3 direct(float3 n, float3 v, float3 l, float3 diffuse, float3 f0, float roughness) {
    float3 h = normalize(v + l);
    float nl = saturate(dot(n,l)), nv = max(0.001, saturate(dot(n,v)));
    float nh = saturate(dot(n,h));
    // Bound the specular lobe for a finite-size studio light.
    float a = roughness*roughness, a2 = max(0.008, a*a);
    float denom = nh*nh*(a2 - 1) + 1;
    float distribution = a2 / (3.141593 * denom * denom);
    float gl = nv*sqrt(nl*nl*(1-a2) + a2);
    float gv = nl*sqrt(nv*nv*(1-a2) + a2);
    float vis = 0.5 / max(gl + gv, 0.0001);
    float3 f = fresnel(f0, dot(v,h));
    return ((1-f)*diffuse/3.141593 + distribution*vis*f)*nl;
}

// Approximate studio reflection with broad light cards, softened as the surface roughens.
float3 environment(float3 r, float rough) {
    float blur = rough * rough;
    float sky = smoothstep(-0.24 - blur, 0.16 + blur, r.y);
    float3 color = lerp(float3(0.024,0.031,0.054), float3(0.28,0.37,0.52), sky);
    float strip = (1-smoothstep(0.03, 0.14 + blur, abs(r.y + 0.24*r.x - 0.52))) * smoothstep(-0.55,0.4,r.x);
    float edge = 1-smoothstep(0.015, 0.08 + blur, abs(r.x + 0.74));
    float softbox = smoothstep(0.76 - blur, 0.86 + 0.1*blur, r.y - 0.29*r.x);
    color += (strip * float3(1.6,1.9,2.3) + edge * float3(0.8,1.2,1.7) + softbox*2.5)
             / (1 + 12*blur);
    color += float3(0.8,0.31,0.09) * smoothstep(0.78, 0.98, dot(r, normalize(float3(1,-0.4,0.2))));
    return color;
}

float4 ModelPS(Fragment f, bool front : SV_IsFrontFace) : SV_Target {
    float3 n = surfaceNormal(f, normalize(f.normal)) * (front ? 1 : -1);
    float3 v = normalize(eye.xyz - f.position);
    float3 albedo = baseMap.Sample(materialSampler, f.uv).rgb * baseMetal.rgb * f.color;
    float2 mr = mrMap.Sample(materialSampler, f.uv).bg * float2(baseMetal.a, emissionRough.a);
    float metal = overrides.x >= 0 ? overrides.x : mr.x;
    float rough = clamp(overrides.y >= 0 ? overrides.y : mr.y, 0.09, 1);
    // Widen highlights on subpixel bevels rather than flickering as they rotate.
    float3 dx = ddx(n), dy = ddy(n);
    float variance = min(0.15, 0.16*(dot(dx,dx) + dot(dy,dy)));
    rough = sqrt(saturate(rough*rough + variance));
    float ao = lerp(1, occlusionMap.Sample(materialSampler, f.uv).r, normalAndAO.y);
    float3 f0 = lerp(0.04, albedo, metal);
    float3 diffuse = (1 - metal)*albedo;
    float shade = visibility(f.position, n);
    float3 main = direct(n, v, key.xyz, diffuse, f0, rough) * float3(3.3,3.15,2.95) * shade;
    float3 rim = direct(n, v, normalize(float3(0.64,0.52,-0.57)), diffuse, f0, rough)
                 * float3(1.15,1.98,3.2);
    float3 ambient = diffuse * lerp(float3(0.064,0.070,0.11), float3(0.33,0.42,0.55), n.y*0.5 + 0.5);
    float3 reflection = environment(reflect(-v, n), rough) * fresnel(f0, dot(n,v)) * (1-0.64*rough);
    float3 emission = emissionMap.Sample(materialSampler, f.uv).rgb * emissionRough.rgb;
    float3 hdr = (main + rim + (ambient + reflection)*ao*(0.58 + 0.42*shade))*key.w + emission;
    return float4(min(hdr, 65000), 1);
}

float4 StudioVS(uint id : SV_VertexID) : SV_Position {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p*float2(2,-2) + float2(-1,1), 0.99999, 1);
}

float4 StudioPS(float4 clip : SV_Position) : SV_Target {
    float2 p = (clip.xy - viewport.xy*0.5) / viewport.z;
    float2 light = p + float2(0.15, 0.19);
    float3 bg = float3(0.0035,0.006,0.012);
    bg += float3(0.020,0.048,0.084) * exp(-3.9*dot(light, light));
    float2 floorUV = (p - float2(0,0.415)) * float2(1.55,7);
    bg += float3(0.012,0.021,0.035)*exp(-dot(floorUV,floorUV));
    float2 contact = floorUV * float2(2.25,4.8);
    bg *= 1 - 0.88*exp(-dot(contact,contact));
    return float4(bg,1);
}
