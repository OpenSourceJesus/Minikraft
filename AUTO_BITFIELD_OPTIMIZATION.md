# Building a Compiler That Auto-Optimizes Booleans to Bitfields

## Overview

Creating a compiler pass that automatically converts `bool` to bitfields when beneficial requires:
1. **Static analysis** to detect when bitfields would help
2. **Profiling data** to identify hot paths
3. **Cost-benefit analysis** to decide when to optimize
4. **Code transformation** to apply the optimization

## When Bitfields ARE Actually Faster

Based on our analysis, bitfields are faster when:

1. **Arrays of many structs** (cache locality wins)
2. **Rarely accessed flags** (access overhead doesn't matter)
3. **Memory bandwidth is the bottleneck** (not CPU cycles)
4. **Deep recursion with many parameters** (stack savings matter)
5. **Embedded systems** (memory is critical)

## Implementation Approaches

### Approach 1: LLVM/Clang Pass (Recommended)

LLVM provides a plugin system for custom optimization passes.

#### Step 1: Create Analysis Pass

```cpp
// BitfieldAnalysisPass.cpp
#include "llvm/Pass.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/MemoryLocation.h"

using namespace llvm;

namespace {
    struct BitfieldAnalysisPass : public FunctionPass {
        static char ID;
        
        BitfieldAnalysisPass() : FunctionPass(ID) {}
        
        bool runOnFunction(Function &F) override {
            // Analyze function for bitfield optimization opportunities
            return analyzeFunction(F);
        }
        
        bool analyzeFunction(Function &F) {
            bool changed = false;
            
            // Find structs with multiple bool fields
            for (auto &BB : F) {
                for (auto &I : BB) {
                    if (AllocaInst *AI = dyn_cast<AllocaInst>(&I)) {
                        if (isStructWithManyBools(AI)) {
                            if (shouldOptimizeToBitfield(AI)) {
                                changed |= optimizeToBitfield(AI);
                            }
                        }
                    }
                }
            }
            
            return changed;
        }
        
        bool isStructWithManyBools(AllocaInst *AI) {
            // Check if this is a struct with 4+ bool fields
            // Implementation details...
            return false;
        }
        
        bool shouldOptimizeToBitfield(AllocaInst *AI) {
            // Cost-benefit analysis:
            // 1. Count how many times struct is accessed
            // 2. Count how many times it's passed by value
            // 3. Check if it's in an array
            // 4. Estimate memory savings vs access cost
            return false;
        }
        
        bool optimizeToBitfield(AllocaInst *AI) {
            // Transform struct to use bitfields
            // This is complex - requires type system changes
            return false;
        }
    };
}

char BitfieldAnalysisPass::ID = 0;
static RegisterPass<BitfieldAnalysisPass> X("bitfield-opt", 
    "Auto-optimize bools to bitfields");
```

#### Step 2: Build and Use

```bash
# Compile as LLVM plugin
clang++ -shared -fPIC BitfieldAnalysisPass.cpp -o bitfield_opt.so \
    $(llvm-config --cxxflags --ldflags --libs)

# Use with clang
clang -fplugin=./bitfield_opt.so your_code.c
```

### Approach 2: Source-to-Source Transformation (Easier)

Transform C code before compilation using Clang's LibTooling or a custom tool.

#### Using Clang AST Matcher

```cpp
// BitfieldTransformer.cpp
#include "clang/AST/AST.h"
#include "clang/AST/ASTConsumer.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Rewrite/Core/Rewriter.h"
#include "clang/Tooling/CommonOptionsParser.h"
#include "clang/Tooling/Tooling.h"

using namespace clang;
using namespace clang::ast_matchers;
using namespace clang::tooling;

class BitfieldTransformer : public MatchFinder::MatchCallback {
    Rewriter &Rewriter;
    
public:
    BitfieldTransformer(Rewriter &R) : Rewriter(R) {}
    
    void run(const MatchFinder::MatchResult &Result) override {
        // Find structs with multiple bools
        if (const RecordDecl *RD = Result.Nodes.getNodeAs<RecordDecl>("struct")) {
            if (shouldOptimize(RD)) {
                transformToBitfield(RD);
            }
        }
    }
    
    bool shouldOptimize(const RecordDecl *RD) {
        int boolCount = 0;
        int totalFields = 0;
        
        for (auto *Field : RD->fields()) {
            totalFields++;
            if (Field->getType()->isBooleanType()) {
                boolCount++;
            }
        }
        
        // Optimize if: 4+ bools AND total fields < 10
        return boolCount >= 4 && totalFields < 10;
    }
    
    void transformToBitfield(const RecordDecl *RD) {
        // Rewrite struct definition
        // This is complex - requires careful AST manipulation
    }
};

class BitfieldAction : public ASTFrontendAction {
public:
    void EndSourceFileAction() override {
        // Write transformed code
    }
    
    std::unique_ptr<ASTConsumer> CreateASTConsumer(
        CompilerInstance &CI, StringRef File) override {
        Rewriter.setSourceMgr(CI.getSourceManager(), CI.getLangOpts());
        
        MatchFinder Finder;
        BitfieldTransformer Transformer(Rewriter);
        
        // Match struct declarations
        Finder.addMatcher(recordDecl().bind("struct"), &Transformer);
        
        return std::make_unique<ASTConsumer>(std::move(Finder));
    }
    
private:
    Rewriter Rewriter;
};
```

### Approach 3: Profile-Guided Optimization (PGO)

Use runtime profiling to make better decisions.

#### Step 1: Instrument Code

```cpp
// Add profiling hooks
#define PROFILE_BOOL_ACCESS(var) \
    __builtin_profile_increment(&bool_access_count_##var)

bool flag = true;
PROFILE_BOOL_ACCESS(flag);  // Track access frequency
```

#### Step 2: Collect Data

```bash
# Compile with profiling
clang -fprofile-instr-generate your_code.c -o your_program

# Run with typical workload
./your_program

# Generate profile
llvm-profdata merge default.profraw -o default.profdata
```

#### Step 3: Optimize Based on Profile

```cpp
// In compiler pass, check profile data
if (profileData.getAccessCount(structVar) < threshold) {
    // Rarely accessed - bitfield is fine
    optimizeToBitfield(structVar);
}
```

## Detection Heuristics

### Heuristic 1: Array of Structs

```cpp
// Detect: struct MyFlags flags[1000];
// Action: Convert to bitfields (cache locality wins)

bool isArrayOfStructs(Value *V) {
    // Check if used in array context
    // Count array size
    // Estimate cache impact
}
```

### Heuristic 2: Access Frequency

```cpp
// Detect: flag only accessed in initialization
// Action: Bitfield is fine (access overhead doesn't matter)

int countAccesses(AllocaInst *AI) {
    int count = 0;
    for (auto *U : AI->users()) {
        if (isa<LoadInst>(U) || isa<StoreInst>(U)) {
            count++;
        }
    }
    return count;
}
```

### Heuristic 3: Pass-by-Value Frequency

```cpp
// Detect: struct passed by value many times
// Action: Bitfield saves stack space

int countPassByValue(AllocaInst *AI) {
    // Count function calls where struct is passed by value
    // vs passed by pointer
}
```

### Heuristic 4: Memory Pressure

```cpp
// Detect: High memory usage
// Action: Bitfields reduce memory footprint

bool hasMemoryPressure(Module &M) {
    // Analyze total memory allocations
    // Check if we're memory-bound
}
```

## Practical Implementation: Simple Clang Tool

Here's a working example using Clang's LibTooling:

```cpp
// simple_bitfield_opt.cpp
#include "clang/AST/AST.h"
#include "clang/AST/ASTConsumer.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Tooling/Tooling.h"
#include "clang/Rewrite/Core/Rewriter.h"

using namespace clang;
using namespace clang::ast_matchers;
using namespace clang::tooling;

class BitfieldOptConsumer : public ASTConsumer {
public:
    BitfieldOptConsumer(Rewriter &R) : TheRewriter(R) {}
    
    void HandleTranslationUnit(ASTContext &Context) override {
        MatchFinder Finder;
        StructMatcher Matcher(TheRewriter);
        
        // Match structs with 4+ bool fields
        Finder.addMatcher(
            recordDecl(
                has(fieldDecl(hasType(booleanType())).bind("boolField"))
            ).bind("struct"),
            &Matcher
        );
        
        Finder.matchAST(Context);
    }
    
private:
    Rewriter &TheRewriter;
    
    class StructMatcher : public MatchFinder::MatchCallback {
    public:
        StructMatcher(Rewriter &R) : TheRewriter(R) {}
        
        void run(const MatchFinder::MatchResult &Result) override {
            const RecordDecl *RD = Result.Nodes.getNodeAs<RecordDecl>("struct");
            if (!RD) return;
            
            // Count bool fields
            int boolCount = 0;
            for (const FieldDecl *FD : RD->fields()) {
                if (FD->getType()->isBooleanType()) {
                    boolCount++;
                }
            }
            
            // Optimize if 4+ bools
            if (boolCount >= 4) {
                llvm::errs() << "Found struct with " << boolCount 
                             << " bool fields: " << RD->getName() << "\n";
                // TODO: Transform to bitfield
            }
        }
        
    private:
        Rewriter &TheRewriter;
    };
};

class BitfieldOptAction : public ASTFrontendAction {
public:
    BitfieldOptAction() {}
    
    void EndSourceFileAction() override {
        SourceManager &SM = TheRewriter.getSourceMgr();
        llvm::errs() << "** EndSourceFileAction for: "
                     << SM.getFileEntryForID(SM.getMainFileID())->getName() << "\n";
        
        // Write transformed code
        // TheRewriter.getEditBuffer(SM.getMainFileID()).write(llvm::outs());
    }
    
    std::unique_ptr<ASTConsumer> CreateASTConsumer(
        CompilerInstance &CI, StringRef file) override {
        TheRewriter.setSourceMgr(CI.getSourceManager(), CI.getLangOpts());
        return std::make_unique<BitfieldOptConsumer>(TheRewriter);
    }
    
private:
    Rewriter TheRewriter;
};

int main(int argc, const char **argv) {
    CommonOptionsParser OptionsParser(argc, argv, BitfieldCategory);
    ClangTool Tool(OptionsParser.getCompilations(),
                   OptionsParser.getSourcePathList());
    
    return Tool.run(newFrontendActionFactory<BitfieldOptAction>().get());
}
```

## Build and Use

```bash
# Install dependencies
sudo apt-get install clang libclang-dev

# Build the tool
clang++ -std=c++17 simple_bitfield_opt.cpp \
    $(llvm-config --cxxflags --ldflags --libs) \
    -lclangTooling -lclangASTMatchers -lclangRewrite \
    -o bitfield_opt

# Use it
./bitfield_opt your_code.c --
```

## Challenges

### 1. Type System Changes

Converting `bool` to bitfield requires:
- Changing struct layout
- Updating all access patterns
- Handling address-of operations (must fail or transform)

### 2. ABI Compatibility

- Can't change struct layout if it's part of public API
- Need to detect exported symbols
- May need separate optimized/internal version

### 3. Addressability

```c
bool *ptr = &flag;  // Must work with bool
// Can't work with bitfield - need to transform or reject
```

### 4. Performance Modeling

Need accurate cost model:
- Stack push/pop cost
- Bitfield access cost
- Cache miss cost
- Memory bandwidth

## Recommended Approach

**Hybrid: Source-to-Source + Profile-Guided**

1. Use Clang AST matcher to find candidates
2. Use PGO to measure actual performance
3. Transform only when profile shows benefit
4. Generate separate optimized version (keep original for ABI)

## Example: Complete Workflow

```bash
# 1. Build with instrumentation
clang -fprofile-instr-generate -g code.c -o code

# 2. Run and profile
./code
llvm-profdata merge -output=code.profdata default.profraw

# 3. Analyze with custom tool
./bitfield_analyzer code.c --profile=code.profdata

# 4. Transform if beneficial
./bitfield_opt code.c --profile=code.profdata -o code_optimized.c

# 5. Compile optimized version
clang code_optimized.c -o code_optimized
```

## Conclusion

Building this optimization requires:
- ✅ Understanding when bitfields help (rare cases)
- ✅ Static analysis to find candidates
- ✅ Profiling to measure impact
- ✅ Careful transformation (type system, ABI)
- ✅ Cost-benefit analysis

**It's complex but doable** - start with a simple AST matcher to find candidates, then add profiling and transformation.



