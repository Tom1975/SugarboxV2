// One triangle that covers the viewport (no vertex buffer) : vertex 0, 1, 2 -> (0,0), (2,0), (0,2) in uv.
// uv (0,0) is the top left corner of the viewport. SDL_GPU clip space : y goes up on every backend.
struct Output
{
   float2 uv : TEXCOORD0;
   float4 position : SV_Position;
};

Output main(uint id : SV_VertexID)
{
   Output output;
   const float2 uv = float2((id << 1) & 2, id & 2);
   output.uv = uv;
   output.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
   return output;
}
