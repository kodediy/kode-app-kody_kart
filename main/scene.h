/* SPDX-License-Identifier: GPL-3.0-or-later */
/**
 * @file scene.h
 * @brief A race as the player sees it: the camera that chases a kart, and the karts, items, ramps and decor drawn
 *        over the ground. Pure C, so the host paints the very frames the Dot does.
 */
#ifndef SCENE_H_
#define SCENE_H_
#pragma once

#include <stdint.h>

#include "race.h"
#include "render.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief The chase camera's state. */
typedef struct {
    float angle;   /**< where it looks: it swings round behind the kart, a little late */
    float kick;    /**< 0..1: how much a turbo widens the view */
    float shake;   /**< seconds of shake left */
    float up;      /**< texels higher than on the flat: following a jump */
} scene_cam_t;

/** @brief A time trial's ghost. */
typedef struct { float x, y, z, angle; } scene_ghost_t;

/**
 * @brief Behind a kart that points along @p angle, still.
 * @param c The c.
 * @param angle The angle.
 */
void scene_cam_start(scene_cam_t *c, float angle);

/**
 * @brief One step of the race for the camera that follows @p k.
 * @param c The c.
 * @param k The k.
 * @param dt The dt.
 */
void scene_cam_step(scene_cam_t *c, const kart_t *k, float dt);

/**
 * @brief Where the eye is now, behind racer @p follow (or on its way down to it, in the countdown).
 * @param c The c.
 * @param r The r.
 * @param follow The follow.
 * @param now The now.
 * @param cam The cam.
 */
void scene_cam_view(const scene_cam_t *c, const race_t *r, int follow, uint32_t now, rd_camera_t *cam);

/**
 * @brief Everything on the track, the farthest first. @p ghost may be NULL.
 * @param fb The fb.
 * @param r The r.
 * @param cam The cam.
 * @param ghost The ghost.
 * @param now The now.
 */
void scene_things(uint16_t *fb, const race_t *r, const rd_camera_t *cam, const scene_ghost_t *ghost, uint32_t now);

#ifdef __cplusplus
}
#endif

#endif /* SCENE_H_ */
