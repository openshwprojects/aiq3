/* Client-only, stationary CoD1 BSP misc_model placements. */
#ifndef CG_COD_MODELS_H
#define CG_COD_MODELS_H

void CG_CoDModelsReset( void );
void CG_CoDModelsLoad( void );
void CG_CoDModelsMapRestart( void );
void CG_CoDModelsBeginFrame( stereoFrame_t stereoView );
void CG_CoDModelsAdd( int frameEntityCount );
void CG_CoDModelStats_f( void );
int CG_FrameRefEntityCount( void );

#endif
