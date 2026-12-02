using Microsoft.CodeAnalysis;

namespace Orblit.SourceGenerators
{
    // Placeholder. Once we switch to native extensions this will act as the registrar for all
    // user Orblit classes in the assembly. Think of it as the C# counterpart of a module's register file.
    public class ScriptRegistrarGenerator : ISourceGenerator
    {
        public void Initialize(GeneratorInitializationContext context)
        {
            throw new System.NotImplementedException();
        }

        public void Execute(GeneratorExecutionContext context)
        {
            throw new System.NotImplementedException();
        }
    }
}
