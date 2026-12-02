using System.Reflection;
using System.Runtime.Loader;

namespace Grindstone {
	public class HotReloadContext : AssemblyLoadContext {
		private static readonly Assembly coreAssembly = typeof(HotReloadContext).Assembly;
		private static readonly string coreAssemblyName = coreAssembly.GetName().Name!;

		private AssemblyDependencyResolver resolver;

		public HotReloadContext(string dllPath) : base(isCollectible: true) {
			resolver = new AssemblyDependencyResolver(dllPath);

			AppDomain.CurrentDomain.AssemblyLoad += (s, e) => {
				if (e.LoadedAssembly.GetName().Name == "Grindstone.Script.CSharpCore") {
					Console.WriteLine($"[load] {e.LoadedAssembly.Location} ctx={AssemblyLoadContext.GetLoadContext(e.LoadedAssembly)?.GetType().Name}");
					Console.WriteLine(Environment.StackTrace);
				}
			};
		}

		public Assembly LoadFromAssemblyPathAsMemory(string assemblyPath) {
			string pdbPath = Path.ChangeExtension(assemblyPath, ".pdb");

			using var fs = new FileStream(assemblyPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
			if (File.Exists(pdbPath)) {
				using var pdbFs = new FileStream(pdbPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
				return LoadFromStream(fs, pdbFs);
			}

			return LoadFromStream(fs);
		}

		protected override Assembly? Load(AssemblyName assemblyName) {
			if (assemblyName.Name == coreAssemblyName) {
				return coreAssembly;
			}

			string? assemblyPath = resolver.ResolveAssemblyToPath(assemblyName);
			if (assemblyPath == null) {
				// Fallback to the default context (framework, shared assemblies)
				return null;
			}

			return LoadFromAssemblyPathAsMemory(assemblyPath);
		}
	}
}
