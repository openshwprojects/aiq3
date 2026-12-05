uniform sampler2D u_DiffuseMap;
#if defined(USE_LIGHTMAP)
uniform sampler2D u_LightMap;
varying vec2      var_LightmapTex;
#endif

uniform int       u_AlphaTest;

varying vec2      var_DiffuseTex;

varying vec4      var_Color;


void main()
{
	vec4 color  = texture2D(u_DiffuseMap, var_DiffuseTex);

	float alpha = color.a * var_Color.a;
	if (u_AlphaTest == 1)
	{
		if (alpha == 0.0)
			discard;
	}
	else if (u_AlphaTest == 2)
	{
		if (alpha >= 0.5)
			discard;
	}
	else if (u_AlphaTest == 3)
	{
		if (alpha < 0.5)
			discard;
	}
	
#if defined(USE_LIGHTMAP)
	// Lighting modulates source RGB before framebuffer blending.  It must
	// not attenuate source alpha or the background beneath alpha terrain.
	vec4 lightmap = texture2D(u_LightMap, var_LightmapTex);
  #if defined(RGBM_LIGHTMAP)
	lightmap.rgb *= lightmap.a;
  #endif
	color.rgb *= lightmap.rgb;
#endif
	gl_FragColor.rgb = color.rgb * var_Color.rgb;
	gl_FragColor.a = alpha;
}
