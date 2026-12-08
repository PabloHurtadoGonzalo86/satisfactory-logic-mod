using UnrealBuildTool;
using System.IO;

// Module rules based on Alpakit's "C++ & Blueprint" template, as in mod/SlgSpike, plus the engine-independent
// core (core/ in the repository), copied into Private/SlgCore by scripts/sync_core_into_mod.py.
public class SatisfactoryLogic : ModuleRules
{
	public SatisfactoryLogic(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		// The core keeps file-local helpers in anonymous namespaces with the same names in several files; a unity
		// build would paste those files together and break the one-definition rule, so every file compiles alone.
		bUseUnity = false;

		// The core is plain C++20 without exceptions or RTTI (docs/spec/02-api-nucleo.md section 1).
		bEnableExceptions = false;
		bUseRTTI = false;

		string CoreDir = Path.Combine(ModuleDirectory, "Private", "SlgCore");
		PrivateIncludePaths.Add(Path.Combine(CoreDir, "include"));
		PrivateIncludePaths.Add(Path.Combine(CoreDir, "src"));

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject",
			"Engine",
			"DeveloperSettings",
			"PhysicsCore",
			"InputCore",
			"GeometryCollectionEngine",
			"AnimGraphRuntime",
			"AssetRegistry",
			"NavigationSystem",
			"AIModule",
			"GameplayTasks",
			"SlateCore", "Slate", "UMG",
			"RenderCore",
			"CinematicCamera",
			"Foliage",
			"NetCore",
			// 0.6: FUniqueNetIdRepl::ToString (owner ids for /logic permissions) lives in CoreOnline.
			"CoreOnline",
			"GameplayTags",
			"Json", "JsonUtilities"
		});

		// Header stubs
		PublicDependencyModuleNames.AddRange(new string[] {
			"DummyHeaders",
		});

		if (Target.Type == TargetRules.TargetType.Editor) {
			PublicDependencyModuleNames.AddRange(new string[] {"AnimGraph"});
		}
		PublicDependencyModuleNames.AddRange(new string[] {"FactoryGame", "SML"});
	}
}
