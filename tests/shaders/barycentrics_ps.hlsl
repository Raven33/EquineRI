// Writes SV_Barycentrics, the weights of the triangle's three vertices.
float4 main(float3 barycentrics : SV_Barycentrics) : SV_Target0 { return float4(barycentrics, 1); }
