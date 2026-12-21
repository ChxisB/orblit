# Run-time loader for libfontconfig.so.1.
name fontconfig
soname libfontconfig.so.1
output platform/linuxbsd/fontconfig-so_wrap
include <plugins/linuxbsd_headers/fontconfig/fontconfig.h>
fn	FcBlanks*	FcBlanksCreate	 void
fn	void	FcBlanksDestroy	 FcBlanks*
fn	FcBool	FcBlanksAdd	 FcBlanks*, FcChar32
fn	FcBool	FcBlanksIsMember	 FcBlanks*, FcChar32
fn	const FcChar8*	FcCacheDir	const FcCache*
fn	FcFontSet*	FcCacheCopySet	const FcCache*
fn	const FcChar8*	FcCacheSubdir	const FcCache*, int
fn	int	FcCacheNumSubdir	const FcCache*
fn	int	FcCacheNumFont	const FcCache*
fn	FcBool	FcDirCacheUnlink	const FcChar8*, FcConfig*
fn	FcBool	FcDirCacheValid	const FcChar8*
fn	FcBool	FcDirCacheClean	const FcChar8*, FcBool
fn	void	FcCacheCreateTagFile	const FcConfig*
fn	FcChar8*	FcConfigHome	 void
fn	FcBool	FcConfigEnableHome	 FcBool
fn	FcChar8*	FcConfigFilename	const FcChar8*
fn	FcConfig*	FcConfigCreate	 void
fn	FcConfig*	FcConfigReference	 FcConfig*
fn	void	FcConfigDestroy	 FcConfig*
fn	FcBool	FcConfigSetCurrent	 FcConfig*
fn	FcConfig*	FcConfigGetCurrent	 void
fn	FcBool	FcConfigUptoDate	 FcConfig*
fn	FcBool	FcConfigBuildFonts	 FcConfig*
fn	FcStrList*	FcConfigGetFontDirs	 FcConfig*
fn	FcStrList*	FcConfigGetConfigDirs	 FcConfig*
fn	FcStrList*	FcConfigGetConfigFiles	 FcConfig*
fn	FcChar8*	FcConfigGetCache	 FcConfig*
fn	FcBlanks*	FcConfigGetBlanks	 FcConfig*
fn	FcStrList*	FcConfigGetCacheDirs	const FcConfig*
fn	int	FcConfigGetRescanInterval	 FcConfig*
fn	FcBool	FcConfigSetRescanInterval	 FcConfig*, int
fn	FcFontSet*	FcConfigGetFonts	 FcConfig*, FcSetName
fn	FcBool	FcConfigAppFontAddFile	 FcConfig*,const FcChar8*
fn	FcBool	FcConfigAppFontAddDir	 FcConfig*,const FcChar8*
fn	void	FcConfigAppFontClear	 FcConfig*
fn	FcBool	FcConfigSubstituteWithPat	 FcConfig*, FcPattern*, FcPattern*, FcMatchKind
fn	FcBool	FcConfigSubstitute	 FcConfig*, FcPattern*, FcMatchKind
fn	const FcChar8*	FcConfigGetSysRoot	const FcConfig*
fn	void	FcConfigSetSysRoot	 FcConfig*,const FcChar8*
fn	FcCharSet*	FcCharSetCreate	 void
fn	FcCharSet*	FcCharSetNew	 void
fn	void	FcCharSetDestroy	 FcCharSet*
fn	FcBool	FcCharSetAddChar	 FcCharSet*, FcChar32
fn	FcBool	FcCharSetDelChar	 FcCharSet*, FcChar32
fn	FcCharSet*	FcCharSetCopy	 FcCharSet*
fn	FcBool	FcCharSetEqual	const FcCharSet*,const FcCharSet*
fn	FcCharSet*	FcCharSetIntersect	const FcCharSet*,const FcCharSet*
fn	FcCharSet*	FcCharSetUnion	const FcCharSet*,const FcCharSet*
fn	FcCharSet*	FcCharSetSubtract	const FcCharSet*,const FcCharSet*
fn	FcBool	FcCharSetMerge	 FcCharSet*,const FcCharSet*, FcBool*
fn	FcBool	FcCharSetHasChar	const FcCharSet*, FcChar32
fn	FcChar32	FcCharSetCount	const FcCharSet*
fn	FcChar32	FcCharSetIntersectCount	const FcCharSet*,const FcCharSet*
fn	FcChar32	FcCharSetSubtractCount	const FcCharSet*,const FcCharSet*
fn	FcBool	FcCharSetIsSubset	const FcCharSet*,const FcCharSet*
fn	FcChar32	FcCharSetCoverage	const FcCharSet*, FcChar32, FcChar32*
fn	void	FcValuePrint	const FcValue
fn	void	FcPatternPrint	const FcPattern*
fn	void	FcFontSetPrint	const FcFontSet*
fn	FcStrSet*	FcGetDefaultLangs	 void
fn	void	FcDefaultSubstitute	 FcPattern*
fn	FcBool	FcFileIsDir	const FcChar8*
fn	FcBool	FcFileScan	 FcFontSet*, FcStrSet*, FcFileCache*, FcBlanks*,const FcChar8*, FcBool
fn	FcBool	FcDirScan	 FcFontSet*, FcStrSet*, FcFileCache*, FcBlanks*,const FcChar8*, FcBool
fn	FcBool	FcDirSave	 FcFontSet*, FcStrSet*,const FcChar8*
fn	FcCache*	FcDirCacheLoad	const FcChar8*, FcConfig*, FcChar8**
fn	FcCache*	FcDirCacheRescan	const FcChar8*, FcConfig*
fn	FcCache*	FcDirCacheRead	const FcChar8*, FcBool, FcConfig*
fn	FcCache*	FcDirCacheLoadFile	const FcChar8*,struct stat*
fn	void	FcDirCacheUnload	 FcCache*
fn	FcPattern*	FcFreeTypeQuery	const FcChar8*, int, FcBlanks*, int*
fn	FcFontSet*	FcFontSetCreate	 void
fn	void	FcFontSetDestroy	 FcFontSet*
fn	FcBool	FcFontSetAdd	 FcFontSet*, FcPattern*
fn	FcConfig*	FcInitLoadConfig	 void
fn	FcConfig*	FcInitLoadConfigAndFonts	 void
fn	FcBool	FcInit	 void
fn	void	FcFini	 void
fn	int	FcGetVersion	 void
fn	FcBool	FcInitReinitialize	 void
fn	FcBool	FcInitBringUptoDate	 void
fn	FcStrSet*	FcGetLangs	 void
fn	FcChar8*	FcLangNormalize	const FcChar8*
fn	const FcCharSet*	FcLangGetCharSet	const FcChar8*
fn	FcLangSet*	FcLangSetCreate	 void
fn	void	FcLangSetDestroy	 FcLangSet*
fn	FcLangSet*	FcLangSetCopy	const FcLangSet*
fn	FcBool	FcLangSetAdd	 FcLangSet*,const FcChar8*
fn	FcBool	FcLangSetDel	 FcLangSet*,const FcChar8*
fn	FcLangResult	FcLangSetHasLang	const FcLangSet*,const FcChar8*
fn	FcLangResult	FcLangSetCompare	const FcLangSet*,const FcLangSet*
fn	FcBool	FcLangSetContains	const FcLangSet*,const FcLangSet*
fn	FcBool	FcLangSetEqual	const FcLangSet*,const FcLangSet*
fn	FcChar32	FcLangSetHash	const FcLangSet*
fn	FcStrSet*	FcLangSetGetLangs	const FcLangSet*
fn	FcLangSet*	FcLangSetUnion	const FcLangSet*,const FcLangSet*
fn	FcLangSet*	FcLangSetSubtract	const FcLangSet*,const FcLangSet*
fn	FcObjectSet*	FcObjectSetCreate	 void
fn	FcBool	FcObjectSetAdd	 FcObjectSet*,const char*
fn	void	FcObjectSetDestroy	 FcObjectSet*
fn	FcObjectSet*	FcObjectSetVaBuild	const char*, va_list
fn	FcObjectSet*	FcObjectSetBuild	const char*,...
fn	FcFontSet*	FcFontSetList	 FcConfig*, FcFontSet**, int, FcPattern*, FcObjectSet*
fn	FcFontSet*	FcFontList	 FcConfig*, FcPattern*, FcObjectSet*
fn	FcAtomic*	FcAtomicCreate	const FcChar8*
fn	FcBool	FcAtomicLock	 FcAtomic*
fn	FcChar8*	FcAtomicNewFile	 FcAtomic*
fn	FcChar8*	FcAtomicOrigFile	 FcAtomic*
fn	FcBool	FcAtomicReplaceOrig	 FcAtomic*
fn	void	FcAtomicDeleteNew	 FcAtomic*
fn	void	FcAtomicUnlock	 FcAtomic*
fn	void	FcAtomicDestroy	 FcAtomic*
fn	FcPattern*	FcFontSetMatch	 FcConfig*, FcFontSet**, int, FcPattern*, FcResult*
fn	FcPattern*	FcFontMatch	 FcConfig*, FcPattern*, FcResult*
fn	FcPattern*	FcFontRenderPrepare	 FcConfig*, FcPattern*, FcPattern*
fn	FcFontSet*	FcFontSetSort	 FcConfig*, FcFontSet**, int, FcPattern*, FcBool, FcCharSet**, FcResult*
fn	FcFontSet*	FcFontSort	 FcConfig*, FcPattern*, FcBool, FcCharSet**, FcResult*
fn	void	FcFontSetSortDestroy	 FcFontSet*
fn	FcMatrix*	FcMatrixCopy	const FcMatrix*
fn	FcBool	FcMatrixEqual	const FcMatrix*,const FcMatrix*
fn	void	FcMatrixMultiply	 FcMatrix*,const FcMatrix*,const FcMatrix*
fn	void	FcMatrixRotate	 FcMatrix*, double, double
fn	void	FcMatrixScale	 FcMatrix*, double, double
fn	void	FcMatrixShear	 FcMatrix*, double, double
fn	FcBool	FcNameRegisterObjectTypes	const FcObjectType*, int
fn	FcBool	FcNameUnregisterObjectTypes	const FcObjectType*, int
fn	const FcObjectType*	FcNameGetObjectType	const char*
fn	FcBool	FcNameRegisterConstants	const FcConstant*, int
fn	FcBool	FcNameUnregisterConstants	const FcConstant*, int
fn	const FcConstant*	FcNameGetConstant	const FcChar8*
fn	FcBool	FcNameConstant	const FcChar8*, int*
fn	FcPattern*	FcNameParse	const FcChar8*
fn	FcChar8*	FcNameUnparse	 FcPattern*
fn	FcPattern*	FcPatternCreate	 void
fn	FcPattern*	FcPatternDuplicate	const FcPattern*
fn	void	FcPatternReference	 FcPattern*
fn	FcPattern*	FcPatternFilter	 FcPattern*,const FcObjectSet*
fn	void	FcValueDestroy	 FcValue
fn	FcBool	FcValueEqual	 FcValue, FcValue
fn	FcValue	FcValueSave	 FcValue
fn	void	FcPatternDestroy	 FcPattern*
fn	FcBool	FcPatternEqual	const FcPattern*,const FcPattern*
fn	FcBool	FcPatternEqualSubset	const FcPattern*,const FcPattern*,const FcObjectSet*
fn	FcChar32	FcPatternHash	const FcPattern*
fn	FcBool	FcPatternAdd	 FcPattern*,const char*, FcValue, FcBool
fn	FcBool	FcPatternAddWeak	 FcPattern*,const char*, FcValue, FcBool
fn	FcResult	FcPatternGet	const FcPattern*,const char*, int, FcValue*
fn	FcResult	FcPatternGetWithBinding	const FcPattern*,const char*, int, FcValue*, FcValueBinding*
fn	FcBool	FcPatternDel	 FcPattern*,const char*
fn	FcBool	FcPatternRemove	 FcPattern*,const char*, int
fn	FcBool	FcPatternAddInteger	 FcPattern*,const char*, int
fn	FcBool	FcPatternAddDouble	 FcPattern*,const char*, double
fn	FcBool	FcPatternAddString	 FcPattern*,const char*,const FcChar8*
fn	FcBool	FcPatternAddMatrix	 FcPattern*,const char*,const FcMatrix*
fn	FcBool	FcPatternAddCharSet	 FcPattern*,const char*,const FcCharSet*
fn	FcBool	FcPatternAddBool	 FcPattern*,const char*, FcBool
fn	FcBool	FcPatternAddLangSet	 FcPattern*,const char*,const FcLangSet*
fn	FcBool	FcPatternAddRange	 FcPattern*,const char*,const FcRange*
fn	FcResult	FcPatternGetInteger	const FcPattern*,const char*, int, int*
fn	FcResult	FcPatternGetDouble	const FcPattern*,const char*, int, double*
fn	FcResult	FcPatternGetString	const FcPattern*,const char*, int, FcChar8**
fn	FcResult	FcPatternGetMatrix	const FcPattern*,const char*, int, FcMatrix**
fn	FcResult	FcPatternGetCharSet	const FcPattern*,const char*, int, FcCharSet**
fn	FcResult	FcPatternGetBool	const FcPattern*,const char*, int, FcBool*
fn	FcResult	FcPatternGetLangSet	const FcPattern*,const char*, int, FcLangSet**
fn	FcResult	FcPatternGetRange	const FcPattern*,const char*, int, FcRange**
fn	FcPattern*	FcPatternVaBuild	 FcPattern*, va_list
fn	FcPattern*	FcPatternBuild	 FcPattern*,...
fn	FcChar8*	FcPatternFormat	 FcPattern*,const FcChar8*
fn	FcRange*	FcRangeCreateDouble	 double, double
fn	FcRange*	FcRangeCreateInteger	 FcChar32, FcChar32
fn	void	FcRangeDestroy	 FcRange*
fn	FcRange*	FcRangeCopy	const FcRange*
fn	FcBool	FcRangeGetDouble	const FcRange*, double*, double*
fn	int	FcWeightFromOpenType	 int
fn	int	FcWeightToOpenType	 int
fn	FcChar8*	FcStrCopy	const FcChar8*
fn	FcChar8*	FcStrCopyFilename	const FcChar8*
fn	FcChar8*	FcStrPlus	const FcChar8*,const FcChar8*
fn	void	FcStrFree	 FcChar8*
fn	FcChar8*	FcStrDowncase	const FcChar8*
fn	int	FcStrCmpIgnoreCase	const FcChar8*,const FcChar8*
fn	int	FcStrCmp	const FcChar8*,const FcChar8*
fn	const FcChar8*	FcStrStrIgnoreCase	const FcChar8*,const FcChar8*
fn	const FcChar8*	FcStrStr	const FcChar8*,const FcChar8*
fn	int	FcUtf8ToUcs4	const FcChar8*, FcChar32*, int
fn	FcBool	FcUtf8Len	const FcChar8*, int, int*, int*
fn	int	FcUcs4ToUtf8	 FcChar32, FcChar8 [6]
fn	int	FcUtf16ToUcs4	const FcChar8*, FcEndian, FcChar32*, int
fn	FcBool	FcUtf16Len	const FcChar8*, FcEndian, int, int*, int*
fn	FcChar8*	FcStrDirname	const FcChar8*
fn	FcChar8*	FcStrBasename	const FcChar8*
fn	FcStrSet*	FcStrSetCreate	 void
fn	FcBool	FcStrSetMember	 FcStrSet*,const FcChar8*
fn	FcBool	FcStrSetEqual	 FcStrSet*, FcStrSet*
fn	FcBool	FcStrSetAdd	 FcStrSet*,const FcChar8*
fn	FcBool	FcStrSetAddFilename	 FcStrSet*,const FcChar8*
fn	FcBool	FcStrSetDel	 FcStrSet*,const FcChar8*
fn	void	FcStrSetDestroy	 FcStrSet*
fn	FcStrList*	FcStrListCreate	 FcStrSet*
fn	void	FcStrListFirst	 FcStrList*
fn	FcChar8*	FcStrListNext	 FcStrList*
fn	void	FcStrListDone	 FcStrList*
fn	FcBool	FcConfigParseAndLoad	 FcConfig*,const FcChar8*, FcBool
fn	FcBool	FcConfigParseAndLoadFromMemory	 FcConfig*,const FcChar8*, FcBool
