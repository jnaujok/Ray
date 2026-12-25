/*************************************************************************
*   RayCore's C interface                                                *
*                                                                        *
*   What the RayCore shared library (libRayCore.so, libRayCore.dylib,    *
*   RayCore.dll) exports, for a program that links Ray without its       *
*   headers or IASLib: Unreal Engine's Movie Render Queue pass (0.36)    *
*   and anything else that wants a frame rendered into memory. Plain C,  *
*   so it crosses compilers and runtimes. Everything else in the library *
*   is hidden.                                                           *
*                                                                        *
*   A renderer holds one scene and a pool of threads:                    *
*                                                                        *
*       RayRenderer *r = ray_renderer_create( 0 );        // a thread a  *
*       ray_renderer_load_scene_file( r, "scene.ray" );   //   processor *
*       ray_renderer_set_seed( r, frame, sample );                       *
*       RayFrameSettings s; ray_frame_settings_init( &s );               *
*       s.aovs = 1;                                                      *
*       const RayFrame *f = ray_renderer_render_frame( r, &s ); // blocks*
*       ... f->beauty, f->albedo, f->normal, f->depth ...                *
*       ray_renderer_destroy( r );                                       *
*                                                                        *
*   A frame's buffers belong to the renderer and stay until the next     *
*   frame or ray_renderer_destroy. Functions returning int give 1 for    *
*   success and 0 for failure; ray_renderer_last_error says why.         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __RAYCOREAPI_H__
#define __RAYCOREAPI_H__

#include <stddef.h>
#include <stdint.h>

#if defined( _WIN32 )
    #if defined( RAYCORE_BUILDING )
        #define RAYCORE_API __declspec( dllexport )
    #else
        #define RAYCORE_API __declspec( dllimport )
    #endif
#else
    #define RAYCORE_API __attribute__( ( visibility( "default" ) ) )
#endif

    /* The interface's version: a program built against another refuses to run. */
#define RAYCORE_API_VERSION 7

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RayRenderer RayRenderer;

    /* Denoisers: Ray's own edge-avoiding wavelet filter, Intel's Open
       Image Denoise (in a build with it, ray_has_oidn; else Ray's own), or
       NVIDIA's OptiX denoiser on the GPU (2026-alpha-0.38.5.2; in a build
       with it, ray_has_optix_denoiser; else Open Image Denoise, else Ray's
       own). */
#define RAY_DENOISER_RAY    0
#define RAY_DENOISER_OIDN   1
#define RAY_DENOISER_OPTIX  2

    /* What traces a frame (2026-alpha-0.38.5.4): the CPU's threads, the
       NVIDIA GPU, the GPU if it can trace the scene (else the threads), or
       the GPU beside the threads. A GPU the build (ray_has_gpu), the
       machine or the scene can't use leaves the frame on the threads;
       RayFrame's device and device_why say so. RAY_DEVICE_FARM (1.7.2)
       sends the frames to the render farm (rayengine --serve on other
       machines), and keeps to it from frame to frame; where there is no
       engine to be had, the threads trace the frame. */
#define RAY_DEVICE_CPU      0
#define RAY_DEVICE_GPU      1
#define RAY_DEVICE_AUTO     2
#define RAY_DEVICE_HYBRID   3
#define RAY_DEVICE_FARM     4

    /* A rendered frame. Rows from the top, left to right. */
typedef struct RayFrame
{
    int             width;
    int             height;
    const float    *beauty;     /* red, green, blue, alpha (1): linear, unclipped, before the color model */
    const uint8_t  *display;    /* red, green, blue: the scene's color model's bytes, as raythrower writes them */
    const float    *albedo;     /* red, green, blue; NULL unless asked for */
    const float    *normal;     /* x, y, z in the scene's space; NULL unless asked for */
    const float    *depth;      /* along the camera ray, 1e10 where nothing was met; NULL unless asked for */
    uint64_t        rays;       /* every ray cast */
    uint64_t        camera_rays;
    double          seconds;    /* wall time */
    const char     *device;     /* what traced it: "cpu", "cuda", "hybrid" or "farm" (2026-alpha-0.38.5.4) */
    const char     *device_why; /* why that isn't what was asked for; "" when it is */
    int             farm_engines;   /* on the farm: how many engines, */
    int             farm_threads;   /* and how many of their threads, it had at the end (1.7.2) */
} RayFrame;

    /* Called after each pass of a progressive frame, with the picture so far
       (beauty and display only) and the size of the blocks just finished
       (1 last). */
typedef void ( *RayPassCallback )( void *user, const RayFrame *frame, int step );

typedef struct RayFrameSettings
{
    int             width;          /* 0: the scene's */
    int             height;
    int             aovs;           /* 1: also albedo, normal and depth */
    int             samples;        /* camera rays a pixel (a stratified grid); 0: the scene's sampler */
    int             max_bounces;    /* the deepest a ray is traced; 0: the scene's */
    double          denoise;        /* the denoiser's strength, 0 (off) to 1; less than 0: the scene's */
    int             denoiser;       /* with denoise: RAY_DENOISER_RAY, RAY_DENOISER_OIDN or RAY_DENOISER_OPTIX; -1: the scene's */
    int             progressive;    /* coarsest block (16 is usual); 0: top-down tiles */
    RayPassCallback on_pass;
    void           *user;
    int             device;         /* RAY_DEVICE_CPU (the default), _GPU, _AUTO, _HYBRID or _FARM */
        /* With RAY_DEVICE_FARM (1.7.2); NULL and 0 are the defaults. */
    const char     *farm;           /* the farm's name; NULL or "": "default" */
    const char     *farm_engines;   /* engines to ask besides those found on the local network: "host" or "host:port", spaces or commas between */
    const char     *farm_key;       /* the farm key's file; NULL or "": this user's, or this machine's */
    int             farm_priority;  /* this render's share of engines that have others, 1 to 10; 0: 5 */
} RayFrameSettings;

    /* RAYCORE_API_VERSION, as the library was built. */
RAYCORE_API int                 ray_api_version( void );
    /* Ray's version, such as "2026-alpha-0.36.1". */
RAYCORE_API const char         *ray_version( void );
    /* 1 if this build has Open Image Denoise. */
RAYCORE_API int                 ray_has_oidn( void );
RAYCORE_API int                 ray_has_optix_denoiser( void );
    /* 1 if this build has the GPU backend and an NVIDIA GPU is there to use
       (2026-alpha-0.38.5.4). */
RAYCORE_API int                 ray_has_gpu( void );

    /* Ray's catalogs, by the names a scene's camera takes them by: camera
       bodies ("body"), lens prescriptions ("lens": "prescription"),
       afocal attachments ("attachment"), film stocks ("colorModel" film
       "stock"), sensors, camera tubes, and filters ("filters"). */
#define RAY_CATALOG_BODIES          0
#define RAY_CATALOG_LENSES          1
#define RAY_CATALOG_ATTACHMENTS     2
#define RAY_CATALOG_FILM_STOCKS     3
#define RAY_CATALOG_SENSORS         4
#define RAY_CATALOG_TUBES           5
#define RAY_CATALOG_FILTERS         6
    /* How many entries a catalog has (0 for an unknown one). */
RAYCORE_API int                 ray_catalog_count( int catalog );
    /* An entry's name and a line describing it; NULL past the end. */
RAYCORE_API const char         *ray_catalog_name( int catalog, int index );
RAYCORE_API const char         *ray_catalog_description( int catalog, int index );

    /* Every setting the scene's own (size, sampler, depth, denoiser), no AOVs,
       top-down. Overrides stay on the scene for the frames after. */
RAYCORE_API void                ray_frame_settings_init( RayFrameSettings *settings );

    /* threads 0: one a processor. NULL if it can't start. */
RAYCORE_API RayRenderer        *ray_renderer_create( int threads );
RAYCORE_API void                ray_renderer_destroy( RayRenderer *renderer );

    /* A scene file (an archive or JSON .ray), or JSON text. */
RAYCORE_API int                 ray_renderer_load_scene_file( RayRenderer *renderer, const char *path );
RAYCORE_API int                 ray_renderer_load_scene_json( RayRenderer *renderer, const char *json, size_t length );
    /* Steps the scene to a frame of its animation. */
RAYCORE_API int                 ray_renderer_set_frame( RayRenderer *renderer, double frame );
    /* The noise seed of the frames after this: the same frame and sample
       always render the same; 0, 0 is the scene's own noise. */
RAYCORE_API void                ray_renderer_set_seed( RayRenderer *renderer, uint64_t frame, uint32_t sample );

    /* Renders a frame and returns when it is done; NULL if it failed or was
       stopped. settings NULL: the defaults. */
RAYCORE_API const RayFrame     *ray_renderer_render_frame( RayRenderer *renderer, const RayFrameSettings *settings );
    /* From another thread: stops the frame being rendered. */
RAYCORE_API void                ray_renderer_stop( RayRenderer *renderer );

RAYCORE_API const char         *ray_renderer_last_error( const RayRenderer *renderer );

#ifdef __cplusplus
}
#endif

#endif /* __RAYCOREAPI_H__ */
