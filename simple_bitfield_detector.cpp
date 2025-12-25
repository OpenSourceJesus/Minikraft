// Simple tool to detect structs that could benefit from bitfield optimization
// Compile with: clang++ -std=c++17 simple_bitfield_detector.cpp \
//   $(llvm-config --cxxflags --ldflags --libs) \
//   -lclangTooling -lclangASTMatchers -o bitfield_detector

#include "clang/AST/AST.h"
#include "clang/AST/ASTConsumer.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Tooling/CommonOptionsParser.h"
#include "clang/Tooling/Tooling.h"
#include "llvm/Support/CommandLine.h"

using namespace clang;
using namespace clang::ast_matchers;
using namespace clang::tooling;

static llvm::cl::OptionCategory BitfieldCategory("Bitfield Optimizer Options");

class BitfieldDetector : public MatchFinder::MatchCallback {
public:
    void run(const MatchFinder::MatchResult &Result) override {
        const RecordDecl *RD = Result.Nodes.getNodeAs<RecordDecl>("struct");
        if (!RD || RD->getName().empty()) return;
        
        // Count bool fields
        int boolCount = 0;
        int totalFields = 0;
        bool hasAddressTaken = false;
        
        for (const FieldDecl *FD : RD->fields()) {
            totalFields++;
            if (FD->getType()->isBooleanType()) {
                boolCount++;
            }
        }
        
        // Check if any field's address is taken
        // (Simplified - would need more analysis in real implementation)
        
        // Heuristic: Optimize if 4+ bools and < 10 total fields
        if (boolCount >= 4 && totalFields < 10) {
            llvm::outs() << "✓ Candidate for bitfield optimization:\n";
            llvm::outs() << "  Struct: " << RD->getName() << "\n";
            llvm::outs() << "  Location: " << RD->getLocation().printToString(
                Result.Context->getSourceManager()) << "\n";
            llvm::outs() << "  Bool fields: " << boolCount << " / " 
                         << totalFields << " total\n";
            llvm::outs() << "  Estimated memory savings: " 
                         << (boolCount * 7) << " bytes per instance\n";
            llvm::outs() << "  Recommendation: Convert to bitfield if:\n";
            llvm::outs() << "    - Used in arrays (cache locality)\n";
            llvm::outs() << "    - Rarely accessed (access overhead minimal)\n";
            llvm::outs() << "    - Memory-constrained environment\n";
            llvm::outs() << "\n";
        }
    }
};

class BitfieldDetectorConsumer : public ASTConsumer {
public:
    BitfieldDetectorConsumer() {
        Matcher.addMatcher(
            recordDecl(
                isStruct(),
                has(fieldDecl(hasType(booleanType())))
            ).bind("struct"),
            &Detector
        );
    }
    
    void HandleTranslationUnit(ASTContext &Context) override {
        Matcher.matchAST(Context);
    }
    
private:
    MatchFinder Matcher;
    BitfieldDetector Detector;
};

class BitfieldDetectorAction : public ASTFrontendAction {
public:
    std::unique_ptr<ASTConsumer> CreateASTConsumer(
        CompilerInstance &CI, StringRef file) override {
        return std::make_unique<BitfieldDetectorConsumer>();
    }
};

int main(int argc, const char **argv) {
    CommonOptionsParser OptionsParser(argc, argv, BitfieldCategory);
    ClangTool Tool(OptionsParser.getCompilations(),
                   OptionsParser.getSourcePathList());
    
    llvm::outs() << "=== Bitfield Optimization Detector ===\n";
    llvm::outs() << "Scanning for structs with multiple bool fields...\n\n";
    
    int result = Tool.run(newFrontendActionFactory<BitfieldDetectorAction>().get());
    
    if (result == 0) {
        llvm::outs() << "\n=== Analysis Complete ===\n";
        llvm::outs() << "Review candidates above and manually convert to bitfields\n";
        llvm::outs() << "if they meet the optimization criteria.\n";
    }
    
    return result;
}



