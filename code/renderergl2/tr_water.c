/*
===========================================================================
Water rendering and simulation (GLSL #460)
===========================================================================
*/

#include "tr_local.h"

#define WATER_GRID 64
#define MAX_WATER_SIMS 64

static waterSim_t waterSims[MAX_WATER_SIMS];
static int numWaterSims = 0;

static float waterBaseZ[SHADER_MAX_VERTEXES];
static int waterBaseZCount = 0;

static void R_WaterSaveBaseZ(void) {
	int i;
	waterBaseZCount = tess.numVertexes;
	if (waterBaseZCount > SHADER_MAX_VERTEXES) {
		waterBaseZCount = SHADER_MAX_VERTEXES;
	}
	for (i = 0; i < waterBaseZCount; i++) {
		waterBaseZ[i] = tess.xyz[i][2];
	}
}

static void R_WaterRestoreBaseZ(void) {
	int i;
	for (i = 0; i < waterBaseZCount; i++) {
		tess.xyz[i][2] = waterBaseZ[i];
	}
}

static float R_WaterWave(float amp, float wlen, float spd, float dirx, float diry, float x, float y, float time) {
	const float pi = 3.14159265f;
	float freq = 2.0f * pi / wlen;
	float phase = spd * freq;
	float theta = (dirx * x) + (diry * y);
	return amp * sinf(theta * freq + time * phase);
}

static void R_WaterApplyDisplacement(const vec2_t boundsMin, const vec2_t boundsMax, float time) {
	float sizeX = boundsMax[0] - boundsMin[0];
	float sizeY = boundsMax[1] - boundsMin[1];
	int i;

	if (sizeX <= 0.0f || sizeY <= 0.0f) {
		return;
	}

	for (i = 0; i < tess.numVertexes; i++) {
		float x = tess.xyz[i][0];
		float y = tess.xyz[i][1];
		float bx = (x - boundsMin[0]) / sizeX;
		float by = (y - boundsMin[1]) / sizeY;
		float edge = fminf(bx, fminf(1.0f - bx, fminf(by, 1.0f - by)));
		float h = 0.0f;
		float baseZ = tess.xyz[i][2] - 2.5f;
		float z;

		edge = edge - 0.04f;
		edge = edge * 16.0f;
		if (edge < 0.0f) edge = 0.0f;
		if (edge > 1.0f) edge = 1.0f;
		edge = edge * edge;
		edge = edge * edge;

		h += R_WaterWave(2.0f,  300.0f, 140.0f,  1.0f,  0.3f, x, y, time);
		h += R_WaterWave(1.5f,  200.0f, 60.0f, -0.7f,  0.7f, x, y, time);
		h += R_WaterWave(1.0f,   140.0f, 40.0f,  0.3f, -1.0f, x, y, time);
		h += R_WaterWave(0.5f,   90.0f, 30.0f, -0.5f, -0.5f, x, y, time);
		float jx = sinf(x * 0.013f + time * 0.7f);
		float jy = sinf(y * 0.017f - time * 0.5f);
		float jitter = jx * jy;
		float center = edge * edge;
		float amp = 3.5f * (1.0f + 0.15f * jitter * center);
		h *= amp;
		float hshape = tanhf(h * 0.35f) / 0.35f;
		h = hshape;

		z = baseZ + h * edge;
		if (z < baseZ - 2.0f) z = baseZ - 2.0f;
		if (z > baseZ + 6.0f) z = baseZ + 6.0f;
		tess.xyz[i][2] = z;
	}
}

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
		if (fabs(w->boundsMin[0] - boundsMin[0]) > eps) continue;
		if (fabs(w->boundsMin[1] - boundsMin[1]) > eps) continue;
		if (fabs(w->boundsMax[0] - boundsMax[0]) > eps) continue;
		if (fabs(w->boundsMax[1] - boundsMax[1]) > eps) continue;
		return w;
	}
	return NULL;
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
	int next = (w->cur + 1) & 1;
	float (*cur)[WATER_GRID] = w->buf[w->cur];
	float (*prev)[WATER_GRID] = w->buf[next];

	for (int y = 1; y < WATER_GRID - 1; y++) {
		for (int x = 1; x < WATER_GRID - 1; x++) {
			float h = (cur[y-1][x] + cur[y+1][x] + cur[y][x-1] + cur[y][x+1]) * 0.5f - prev[y][x];
			h *= 0.99f;
			prev[y][x] = h;
		}
	}

	w->cur = next;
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
		float dx = origin[0] - waterSims[i].origin[0];
		float dy = origin[1] - waterSims[i].origin[1];
		float dist = sqrt(dx*dx + dy*dy);
		float size = waterSims[i].scale * WATER_GRID;
		if (dist < size) {
			R_WaterSim_Disturb(&waterSims[i], origin[0], origin[1], strength);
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
	if (!w) return;

	R_WaterSim_Update(w);
	R_WaterSim_Update(w);

	tess.currentStageIteratorFunc = RB_StageIteratorWater;
}

void RB_StageIteratorWater(void) {
	vec2_t boundsMin, boundsMax;
	R_GetTessBounds2D(boundsMin, boundsMax);
	waterSim_t *w = R_FindWaterSimForSurface(tess.shader->name, boundsMin, boundsMax);
	if (!w || tr.waterShader.program == 0) {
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

	// Wave texture
	if (!w->waveTexture) {
		qglGenTextures(1, &w->waveTexture);
		qglBindTexture(GL_TEXTURE_2D, w->waveTexture);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		qglTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, WATER_GRID, WATER_GRID, 0,
			GL_RED, GL_FLOAT, NULL);
	}
	qglBindTexture(GL_TEXTURE_2D, w->waveTexture);
	qglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WATER_GRID, WATER_GRID,
		GL_RED, GL_FLOAT, w->buf[w->cur]);

	GL_Cull(CT_TWO_SIDED);
	GLSL_BindProgram(&tr.waterShader);

	mat4_t mvp;
	Com_Memcpy(mvp, glState.modelviewProjection, sizeof(mvp));
	GLSL_SetUniformMat4(&tr.waterShader, UNIFORM_MODELVIEWPROJECTIONMATRIX, mvp);
	GLSL_SetUniformFloat(&tr.waterShader, UNIFORM_TIME, backEnd.refdef.time * 0.001f);
	GLSL_SetUniformVec3(&tr.waterShader, UNIFORM_VIEWORIGIN, backEnd.refdef.vieworg);

	qglActiveTexture(GL_TEXTURE0 + TB_WAVEMAP);
	qglBindTexture(GL_TEXTURE_2D, w->waveTexture);
	qglActiveTexture(GL_TEXTURE0);
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_WAVEMAP, TB_WAVEMAP);

	vec4_t waveOrigin;
	waveOrigin[0] = w->boundsMin[0];
	waveOrigin[1] = w->boundsMin[1];
	waveOrigin[2] = w->boundsMax[0] - w->boundsMin[0];
	waveOrigin[3] = w->boundsMax[1] - w->boundsMin[1];
	GLSL_SetUniformVec4(&tr.waterShader, UNIFORM_WAVEORIGIN, waveOrigin);
	GLSL_SetUniformFloat(&tr.waterShader, UNIFORM_WAVEAMP, 1.0f);

	GL_BindToTMU(tr.renderImage, TB_COLORMAP);
	GLSL_SetUniformInt(&tr.waterShader, UNIFORM_SCREENIMAGEMAP, TB_COLORMAP);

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

	R_WaterSaveBaseZ();
	R_WaterApplyDisplacement(boundsMin, boundsMax, backEnd.refdef.time * 0.001f);

	qglEnable(GL_POLYGON_OFFSET_FILL);
	qglPolygonOffset(-4.0f, -4.0f);

	RB_UpdateTessVao(ATTR_POSITION | ATTR_COLOR);
	qglDrawElements(GL_PATCHES, tess.numIndexes, GL_INDEX_TYPE,
		(void*)(tess.firstIndex * sizeof(glIndex_t)));

	qglDisable(GL_POLYGON_OFFSET_FILL);
	qglPolygonOffset(0.0f, 0.0f);

	R_WaterRestoreBaseZ();
}
