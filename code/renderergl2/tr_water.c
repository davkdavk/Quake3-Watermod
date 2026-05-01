/*
===========================================================================
Water rendering and simulation (GLSL #460)
===========================================================================
*/

#include "tr_local.h"
#include <stdio.h>

#define WATER_GRID 256
#define MAX_WATER_SIMS 64

static waterSim_t waterSims[MAX_WATER_SIMS];
static int numWaterSims = 0;
static float rippleClear[WATER_GRID * WATER_GRID];

typedef struct {
	uint16_t a;
	uint16_t b;
	int count;
} waterEdge_t;

static void R_GetTessBounds2D(vec2_t outMin, vec2_t outMax) {
	if (!tess.numVertexes) {
		outMin[0] = outMin[1] = 0.0f;
		outMax[0] = outMax[1] = 0.0f;
		return;
	}
	outMin[0] = outMax[0] = tess.xyz[0][0];
	outMin[1] = outMax[1] = tess.xyz[0][1];
	for (int i = 1; i < tess.numVertexes; i++) {
		float x = tess.xyz[i][0];
		float y = tess.xyz[i][1];
		if (x < outMin[0]) outMin[0] = x;
		if (x > outMax[0]) outMax[0] = x;
		if (y < outMin[1]) outMin[1] = y;
		if (y > outMax[1]) outMax[1] = y;
	}
}

static waterSim_t *R_FindWaterSimForSurface(const char *shaderName, const vec2_t boundsMin, const vec2_t boundsMax) {
	const float eps = 1.0f;
	for (int i = 0; i < numWaterSims; i++) {
		waterSim_t *w = &waterSims[i];
		if (!w->valid) continue;
		if (Q_stricmp(w->shaderName, shaderName) != 0) continue;
		if (boundsMax[0] < w->boundsMin[0] - eps || boundsMin[0] > w->boundsMax[0] + eps) continue;
		if (boundsMax[1] < w->boundsMin[1] - eps || boundsMin[1] > w->boundsMax[1] + eps) continue;
		return w;
	}
	return NULL;
}

static void R_ApplyWaterEdgeFromMesh(void) {
	if (tess.numIndexes < 3 || tess.numVertexes <= 0) {
		return;
	}

	int numEdges = tess.numIndexes;
	int hashSize = numEdges * 2 + 1;
	int *hash = ri.Hunk_AllocateTempMemory(sizeof(int) * hashSize);
	waterEdge_t *edges = ri.Hunk_AllocateTempMemory(sizeof(waterEdge_t) * numEdges);
	qboolean *boundary = ri.Hunk_AllocateTempMemory(sizeof(qboolean) * tess.numVertexes);
	qboolean *nearBoundary = ri.Hunk_AllocateTempMemory(sizeof(qboolean) * tess.numVertexes);
	Com_Memset(hash, 0xff, sizeof(int) * hashSize);
	Com_Memset(boundary, 0, sizeof(qboolean) * tess.numVertexes);
	Com_Memset(nearBoundary, 0, sizeof(qboolean) * tess.numVertexes);
	int numUnique = 0;

	for (int i = 0; i < tess.numIndexes; i += 3) {
		int tri[3] = { tess.indexes[i], tess.indexes[i + 1], tess.indexes[i + 2] };
		for (int e = 0; e < 3; e++) {
			int a = tri[e];
			int b = tri[(e + 1) % 3];
			if (a > b) {
				int t = a;
				a = b;
				b = t;
			}
			unsigned int key = ((unsigned int)a << 16) | (unsigned int)b;
			int idx = (int)(key % (unsigned int)hashSize);
			while (hash[idx] != -1) {
				int ei = hash[idx];
				if (edges[ei].a == a && edges[ei].b == b) {
					edges[ei].count++;
					break;
				}
				idx = (idx + 1) % hashSize;
			}
			if (hash[idx] == -1) {
				edges[numUnique].a = (uint16_t)a;
				edges[numUnique].b = (uint16_t)b;
				edges[numUnique].count = 1;
				hash[idx] = numUnique;
				numUnique++;
			}
		}
	}

	for (int i = 0; i < numUnique; i++) {
		if (edges[i].count == 1) {
			boundary[edges[i].a] = qtrue;
			boundary[edges[i].b] = qtrue;
		}
	}

	for (int i = 0; i < tess.numIndexes; i += 3) {
		int a = tess.indexes[i];
		int b = tess.indexes[i + 1];
		int c = tess.indexes[i + 2];
		if (boundary[a] || boundary[b] || boundary[c]) {
			nearBoundary[a] = qtrue;
			nearBoundary[b] = qtrue;
			nearBoundary[c] = qtrue;
		}
	}

	for (int i = 0; i < tess.numVertexes; i++) {
		float edge = 1.0f;
		if (boundary[i]) {
			edge = 0.0f;
		} else if (nearBoundary[i]) {
			edge = 0.5f;
		}
		tess.color[i][3] = (unsigned short)(edge * 65535.0f);
	}

	ri.Hunk_FreeTempMemory(nearBoundary);
	ri.Hunk_FreeTempMemory(boundary);
	ri.Hunk_FreeTempMemory(edges);
	ri.Hunk_FreeTempMemory(hash);
}

qboolean R_WaterSim_WorldToUV(const waterSim_t *w, const vec3_t origin, vec2_t outUV) {
	float sizeX = w->boundsMax[0] - w->boundsMin[0];
	float sizeY = w->boundsMax[1] - w->boundsMin[1];

	if (sizeX <= 0.0f || sizeY <= 0.0f) {
		return qfalse;
	}

	outUV[0] = (origin[0] - w->boundsMin[0]) / sizeX;
	outUV[1] = (origin[1] - w->boundsMin[1]) / sizeY;

	if (outUV[0] < 0.0f || outUV[0] > 1.0f || outUV[1] < 0.0f || outUV[1] > 1.0f) {
		return qfalse;
	}

	return qtrue;
}

waterSim_t *R_CreateWaterSim(const char *shaderName, vec3_t origin, float scale) {
	vec2_t boundsMin, boundsMax;
	R_GetTessBounds2D(boundsMin, boundsMax);

	waterSim_t *w = R_FindWaterSimForSurface(shaderName, boundsMin, boundsMax);
	if (w) {
		return w;
	}

	if (numWaterSims >= MAX_WATER_SIMS) return NULL;

	w = &waterSims[numWaterSims++];
	memset(w, 0, sizeof(*w));
	Q_strncpyz(w->shaderName, shaderName, sizeof(w->shaderName));

	float minX = boundsMin[0];
	float maxX = boundsMax[0];
	float minY = boundsMin[1];
	float maxY = boundsMax[1];
	float xRange = maxX - minX;
	float yRange = maxY - minY;
	float simRange = xRange;
	if (yRange > simRange) simRange = yRange;

	w->origin[0] = (minX + maxX) * 0.5f;
	w->origin[1] = (minY + maxY) * 0.5f;
	w->origin[2] = origin[2];
	w->scale = simRange / (float)WATER_GRID;
	w->boundsMin[0] = minX;
	w->boundsMin[1] = minY;
	w->boundsMax[0] = maxX;
	w->boundsMax[1] = maxY;
	w->valid = qtrue;

	return w;
}

static void R_WaterSim_Update(waterSim_t *w) {
	return;
}

float R_WaterSim_Height(waterSim_t *w, float wx, float wy) {
	int gx = (int)((wx - w->origin[0]) / w->scale);
	int gy = (int)((wy - w->origin[1]) / w->scale);

	if (gx < 0 || gx >= WATER_GRID - 1 || gy < 0 || gy >= WATER_GRID - 1) {
		return 0.0f;
	}

	float (*b)[WATER_GRID] = w->buf[w->cur];
	float fx = (wx - w->origin[0]) / w->scale - gx;
	float fy = (wy - w->origin[1]) / w->scale - gy;

	float h00 = b[gy][gx];
	float h10 = b[gy][gx+1];
	float h01 = b[gy+1][gx];
	float h11 = b[gy+1][gx+1];

	float hx0 = h00 + (h10 - h00) * fx;
	float hx1 = h01 + (h11 - h01) * fx;
	return hx0 + (hx1 - hx0) * fy;
}

void R_WaterSim_Disturb(waterSim_t *w, float wx, float wy, float strength) {
	if (!w || !w->valid) return;

	int gx = (int)((wx - w->origin[0]) / w->scale);
	int gy = (int)((wy - w->origin[1]) / w->scale);

	if (gx <= 1 || gx >= WATER_GRID - 2 || gy <= 1 || gy >= WATER_GRID - 2) return;

	w->buf[w->cur][gy][gx] += strength;
}

void RE_WaterImpact(const vec3_t origin, float strength) {
	for (int i = 0; i < numWaterSims; i++) {
		if (!waterSims[i].valid) continue;
		float planeZ = waterSims[i].origin[2] - 10.0f;
		if (origin[0] < waterSims[i].boundsMin[0] || origin[0] > waterSims[i].boundsMax[0] ||
			origin[1] < waterSims[i].boundsMin[1] || origin[1] > waterSims[i].boundsMax[1]) {
			continue;
		}
		vec3_t hitOrigin = { origin[0], origin[1], planeZ };
		R_WaterSim_Disturb(&waterSims[i], hitOrigin[0], hitOrigin[1], strength);
		if (R_WaterSim_WorldToUV(&waterSims[i], hitOrigin, waterSims[i].hit.uv)) {
			waterSims[i].hit.strength = strength;
			waterSims[i].hit.pending = qtrue;
		}
	}
}

void R_CheckWaterSurface(void) {
	vec3_t worldOrigin;
	vec2_t boundsMin, boundsMax;
	R_GetTessBounds2D(boundsMin, boundsMax);

	worldOrigin[0] = (boundsMin[0] + boundsMax[0]) * 0.5f;
	worldOrigin[1] = (boundsMin[1] + boundsMax[1]) * 0.5f;

	float maxZ = tess.xyz[0][2];
	for (int i = 1; i < tess.numVertexes; i++) {
		if (tess.xyz[i][2] > maxZ) maxZ = tess.xyz[i][2];
	}
	worldOrigin[2] = maxZ;

	waterSim_t *w = R_CreateWaterSim(tess.shader->name, worldOrigin, 0.0f);
	if (!w) {
		return;
	}
	w->isLava = (tess.shader->contentFlags & CONTENTS_LAVA) ? qtrue : qfalse;
	// Expand sim bounds to include current surface bounds
	float newMinX = fminf(w->boundsMin[0], boundsMin[0]);
	float newMinY = fminf(w->boundsMin[1], boundsMin[1]);
	float newMaxX = fmaxf(w->boundsMax[0], boundsMax[0]);
	float newMaxY = fmaxf(w->boundsMax[1], boundsMax[1]);
	if (newMinX != w->boundsMin[0] || newMinY != w->boundsMin[1] ||
		newMaxX != w->boundsMax[0] || newMaxY != w->boundsMax[1]) {
		w->boundsMin[0] = newMinX;
		w->boundsMin[1] = newMinY;
		w->boundsMax[0] = newMaxX;
		w->boundsMax[1] = newMaxY;
		w->origin[0] = (newMinX + newMaxX) * 0.5f;
		w->origin[1] = (newMinY + newMaxY) * 0.5f;
		if (worldOrigin[2] > w->origin[2]) {
			w->origin[2] = worldOrigin[2];
		}
		float xRange = newMaxX - newMinX;
		float yRange = newMaxY - newMinY;
		float simRange = xRange > yRange ? xRange : yRange;
		if (simRange > 0.0f) {
			w->scale = simRange / (float)WATER_GRID;
		}
	}
	// Make the shader permanently use water iterator
	if (tess.shader) {
		tess.shader->optimalStageIteratorFunc = RB_StageIteratorWater;
	}

	R_WaterSim_Update(w);
	R_WaterSim_Update(w);

	R_ApplyWaterEdgeFromMesh();

	if ((tess.shader->contentFlags & CONTENTS_WATER) ||
		strstr(tess.shader->name, "liquids/")) {
		tess.currentStageIteratorFunc = RB_StageIteratorWater;
	}
}

void RB_StageIteratorWater(void) {
	vec2_t boundsMin, boundsMax;
	R_GetTessBounds2D(boundsMin, boundsMax);
	waterSim_t *w = R_FindWaterSimForSurface(tess.shader->name, boundsMin, boundsMax);
	if (!w || tr.waterShader.program == 0) {
		if (tr.waterShader.program == 0) {
			Com_Printf("WATER_ERROR: tr.waterShader.program is ZERO\n");
		}
		RB_StageIteratorGeneric();
		return;
	}

	// Only draw water during the main scene pass, not during portal/mirror passes
	if (tr.viewParms.isPortal || tr.viewParms.isMirror) {
		return;
	}

	// Skip water during depth/shadow passes
	if (backEnd.depthFill || (tr.viewParms.flags & (VPF_SHADOWMAP | VPF_DEPTHSHADOW))) {
		return;
	}

	// Prevent dynamic light/pshadow extra passes from re-drawing water
	tess.dlightBits = 0;
	tess.pshadowBits = 0;

	// Skip non-main refdef passes (e.g. hyperspace, noworldmodel)
	if (backEnd.refdef.rdflags & (RDF_NOWORLDMODEL | RDF_HYPERSPACE)) {
		return;
	}

	// Avoid multiple water draws per frame (e.g. dlight passes)
	if (w->lastDrawTag == backEnd.refdef.time) {
		return;
	}
	w->lastDrawTag = backEnd.refdef.time;

	// Trigger impacts when view crosses water plane (independent of CONTENTS_WATER)
	{
		const float planeZ = w->origin[2] - 10.0f;
		const vec3_t vieworg = { backEnd.refdef.vieworg[0], backEnd.refdef.vieworg[1], backEnd.refdef.vieworg[2] };
		qboolean inBounds = (vieworg[0] >= w->boundsMin[0] && vieworg[0] <= w->boundsMax[0] &&
			vieworg[1] >= w->boundsMin[1] && vieworg[1] <= w->boundsMax[1]);
		qboolean inWater = inBounds && (vieworg[2] < planeZ);

		if (!inBounds) {
			w->wasInWater = qfalse;
		} else if (inWater != w->wasInWater) {
			float strength = inWater ? 2.0f : 1.0f;
			R_WaterSim_Disturb(w, vieworg[0], vieworg[1], strength);
			if (R_WaterSim_WorldToUV(w, vieworg, w->hit.uv)) {
				w->hit.strength = strength;
				w->hit.pending = qtrue;
			}
			if (inWater) {
				w->splashEndTime = backEnd.refdef.time + 800;
			}
			w->wasInWater = inWater;
		}
	}

	// Wave texture
	if (!w->waveTexture) {
		qglGenTextures(1, &w->waveTexture);
		qglBindTexture(GL_TEXTURE_2D, w->waveTexture);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		qglTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, WATER_GRID, WATER_GRID, 0,
			GL_RED, GL_FLOAT, rippleClear);
	}
	qglBindTexture(GL_TEXTURE_2D, w->waveTexture);
	qglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WATER_GRID, WATER_GRID,
		GL_RED, GL_FLOAT, w->buf[w->cur]);

	if (!w->rippleTex[0]) {
		qglGenTextures(2, w->rippleTex);
		for (int i = 0; i < 2; i++) {
			qglBindTexture(GL_TEXTURE_2D, w->rippleTex[i]);
			qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
			qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
			qglTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, WATER_GRID, WATER_GRID, 0,
				GL_RED, GL_FLOAT, rippleClear);
		}
		w->rippleCur = 0;
	}

	GL_Cull(CT_TWO_SIDED);
	// Run the Compute Simulation
	if (QGL_VERSION_ATLEAST(4, 3) && tr.waterSimProgram && tr.waterUbo &&
		qglBindBufferBase && qglBindImageTexture && qglDispatchCompute && qglMemoryBarrier) {
		int cur = w->rippleCur;
		int prev = w->rippleCur ^ 1;


		waterParams_t ubo = {0};
		ubo.slot2[0] = r_water_scale ? r_water_scale->value : 0.40f;
		ubo.slot2[1] = r_water_tension ? r_water_tension->value : 0.48f;
		ubo.slot2[2] = r_water_damping ? r_water_damping->value : 0.996f;
		if (w->isLava) {
			ubo.slot2[0] = 0.18f;
			ubo.slot2[1] = 0.62f;
			ubo.slot2[2] = 0.985f;
		}
		float windBoost = 1.0f;
		if (w->splashEndTime > backEnd.refdef.time) {
			float t = (float)(w->splashEndTime - backEnd.refdef.time) / 800.0f;
			windBoost = 1.0f + t * 2.0f;
		}
		ubo.slot2[3] = (r_water_wind ? r_water_wind->value : 1.0f) * windBoost;
		if (w->isLava) {
			ubo.slot2[3] *= 0.3f;
		}
		ubo.slot3[0] = 0.0f;
		ubo.slot3[1] = r_water_enable_wind ? r_water_enable_wind->value : 1.0f;
		ubo.slot3[2] = r_water_enable_disp ? r_water_enable_disp->value : 1.0f;
		ubo.slot3[3] = r_water_cubemap ? r_water_cubemap->value : 0.25f;

		if (w->hit.pending) {
			ubo.slot0[2] = w->hit.strength;
			ubo.slot1[0] = w->hit.uv[0];
			ubo.slot1[1] = w->hit.uv[1];
			w->hit.pending = qfalse;
		}

		// Update UBO
		qglBindBuffer(GL_UNIFORM_BUFFER, tr.waterUbo);
		qglBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ubo), &ubo);
		qglBindBufferBase(GL_UNIFORM_BUFFER, WATER_UBO_BINDING, tr.waterUbo);

		// Execute Simulation
		qglUseProgram(tr.waterSimProgram);
		GLint timeLoc = qglGetUniformLocation(tr.waterSimProgram, "u_Time");
		if (timeLoc >= 0) {
			qglUniform1f(timeLoc, backEnd.refdef.time * 0.001f);
		}
		qglBindImageTexture(0, w->rippleTex[prev], 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
		qglBindImageTexture(1, w->rippleTex[cur], 0, GL_FALSE, 0, GL_READ_WRITE, GL_R32F);
		qglDispatchCompute(WATER_GRID / 8, WATER_GRID / 8, 1);
		qglMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

		w->rippleCur ^= 1;
	}
	GLSL_BindProgram(&tr.waterShader);
	if (qglPatchParameteri) {
		qglPatchParameteri(GL_PATCH_VERTICES, 3);
	}

	mat4_t mvp;
	Com_Memcpy(mvp, glState.modelviewProjection, sizeof(mvp));
	GLSL_SetUniformMat4(&tr.waterShader, UNIFORM_MODELVIEWPROJECTIONMATRIX, mvp);
	GLSL_SetUniformFloat(&tr.waterShader, UNIFORM_TIME, backEnd.refdef.time * 0.001f);
	GLSL_SetUniformVec3(&tr.waterShader, UNIFORM_VIEWORIGIN, backEnd.refdef.vieworg);

	qglActiveTexture(GL_TEXTURE0 + TB_WAVEMAP);
	qglBindTexture(GL_TEXTURE_2D, w->waveTexture);
	qglActiveTexture(GL_TEXTURE0 + TB_RIPPLEMAP);
	qglBindTexture(GL_TEXTURE_2D, w->rippleTex[w->rippleCur]);
	qglActiveTexture(GL_TEXTURE0);
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_WAVEMAP, TB_WAVEMAP);
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_RIPPLEMAP, TB_RIPPLEMAP);

	vec4_t waveOrigin;
	waveOrigin[0] = w->boundsMin[0];
	waveOrigin[1] = w->boundsMin[1];
	waveOrigin[2] = w->boundsMax[0] - w->boundsMin[0];
	waveOrigin[3] = w->boundsMax[1] - w->boundsMin[1];
	GLSL_SetUniformVec4(&tr.waterShader, UNIFORM_WAVEORIGIN, waveOrigin);
	GLSL_SetUniformFloat(&tr.waterShader, UNIFORM_WAVEAMP, 1.0f);
	if (tr.waterUbo && qglBindBufferBase) {
		waterParams_t ubo = {0};
		ubo.slot0[0] = r_waterAlpha->value;
		ubo.slot0[1] = (float)r_waterStyle->integer;
		ubo.slot0[2] = 0.0f;
		ubo.slot0[3] = 0.0f;
		ubo.slot1[0] = 0.0f;
		ubo.slot1[1] = 0.0f;
		ubo.slot1[2] = 0.0f;
		ubo.slot1[3] = 0.0f;
		ubo.slot2[0] = r_water_scale ? r_water_scale->value : 0.40f;
		ubo.slot2[1] = r_water_tension ? r_water_tension->value : 0.48f;
		ubo.slot2[2] = r_water_damping ? r_water_damping->value : 0.996f;
		ubo.slot2[3] = r_water_wind ? r_water_wind->value : 1.0f;
		if (w->isLava) {
			ubo.slot2[0] = 0.18f;
			ubo.slot2[1] = 0.62f;
			ubo.slot2[2] = 0.985f;
			ubo.slot2[3] *= 0.3f;
		}
		ubo.slot3[0] = 0.0f;
		ubo.slot3[1] = r_water_enable_wind ? r_water_enable_wind->value : 1.0f;
		ubo.slot3[2] = r_water_enable_disp ? r_water_enable_disp->value : 1.0f;
		ubo.slot3[3] = r_water_cubemap ? r_water_cubemap->value : 0.25f;
		if (w->hit.pending) {
			ubo.slot0[2] = w->hit.strength;
			ubo.slot1[0] = w->hit.uv[0];
			ubo.slot1[1] = w->hit.uv[1];
			w->hit.pending = qfalse;
		}
		qglBindBuffer(GL_UNIFORM_BUFFER, tr.waterUbo);
		qglBufferData(GL_UNIFORM_BUFFER, sizeof(ubo), NULL, GL_DYNAMIC_DRAW);
		qglBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ubo), &ubo);
		qglBindBufferBase(GL_UNIFORM_BUFFER, WATER_UBO_BINDING, tr.waterUbo);
		qglBindBuffer(GL_UNIFORM_BUFFER, 0);
	}

	GL_BindToTMU(tr.renderImage, TB_COLORMAP);
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_SCREENIMAGEMAP, TB_COLORMAP);
	GL_BindToTMU(tr.renderDepthImage, TB_LIGHTMAP);
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_SCREENDEPTHMAP, TB_LIGHTMAP);

	if (r_cubeMapping->integer && !(tr.viewParms.flags & VPF_NOCUBEMAPS) && tess.cubemapIndex) {
		cubemap_t *cubemap = &tr.cubemaps[tess.cubemapIndex - 1];
		if (cubemap->image) {
			GL_BindToTMU(cubemap->image, TB_CUBEMAP);
		}
	}
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_CUBEMAP, TB_CUBEMAP);

	vec4_t viewInfo;
	viewInfo[0] = (float)glConfig.vidWidth;
	viewInfo[1] = (float)glConfig.vidHeight;
	viewInfo[2] = 0.0f;
	viewInfo[3] = 0.0f;
	GLSL_SetUniformVec4(&tr.waterShader, UNIFORM_VIEWINFO, viewInfo);

	GL_State(GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA);

	qglEnable(GL_POLYGON_OFFSET_FILL);
	qglPolygonOffset(-4.0f, -4.0f);

	RB_UpdateTessVao(ATTR_POSITION | ATTR_COLOR);
	qglDrawElements(GL_PATCHES, tess.numIndexes, GL_INDEX_TYPE,
		(void*)(tess.firstIndex * sizeof(glIndex_t)));

	qglDisable(GL_POLYGON_OFFSET_FILL);
	// Restore GL state after water draw
	qglUseProgram(0);
	if (qglPatchParameteri) {
		qglPatchParameteri(GL_PATCH_VERTICES, 3);
	}
	qglActiveTexture(GL_TEXTURE0 + TB_RIPPLEMAP);
	qglBindTexture(GL_TEXTURE_2D, 0);
	qglActiveTexture(GL_TEXTURE0 + TB_WAVEMAP);
	qglBindTexture(GL_TEXTURE_2D, 0);
	qglActiveTexture(GL_TEXTURE0);
	qglBindBuffer(GL_UNIFORM_BUFFER, 0);
	qglPolygonOffset(0.0f, 0.0f);
}
