#pragma once

struct cl_entity_s;
typedef struct cl_entity_s cl_entity_t;

// Sistema local de skins/viewmodels.
// Layout esperado:
//   cstrike/models/mod/<weapon>/<skin>/v_<weapon>.mdl
// Exemplo:
//   cstrike/models/mod/ak47/WCG/v_ak47.mdl

void SkinModel_RegisterCommands();
const char *SkinModel_ResolveViewModel(const char *defaultViewModel);

// Implementado em cs_weapons.cpp, porque lá existem os objetos static player/g_pWpns.
void SkinModel_ClientApplyActiveViewModel();
void SkinModel_EnforceViewModel();

void SkinModel_SetActiveViewModel(const char *defaultViewModel, const char *resolvedViewModel, int modelIndex);

void SkinModel_ClearActiveViewModel();

int SkinModel_GetActiveViewModelIndex();

const char *SkinModel_GetActiveViewModelPath();

int SkinModel_MenuWeaponCount( void );
const char *SkinModel_MenuWeapon( int index );
int SkinModel_MenuScan( const char *weapon );
const char *SkinModel_MenuSkin( const char *weapon, int index );
int SkinModel_MenuSelected( const char *weapon );
void SkinModel_MenuSelect( const char *weapon, int index );
void SkinModel_MenuRefresh( const char *weapon );

bool SkinModel_ApplyViewModelOverride(cl_entity_t *vm);
