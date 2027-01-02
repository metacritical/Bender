/* Check the exact class test, including a non-exception object which
 * pretends it is an exception. AI-authored by OpenAI GPT-6.3 Astra. */
#include <assert.h>
#include "linalg_metal_objects.h"

@interface TestException : NSException
@end
@implementation TestException
@end
@interface Unrelated : NSObject
@end
@implementation Unrelated
- (BOOL)isKindOfClass:(Class)cls { (void)cls; return YES; }
@end

static NSException *route(id object) {
    @try {
        @throw object;
    } @catch (id caught) {
        NSException *ex = metal_exception(caught);
        if (!ex) @throw;
        return ex;
    }
}

int main(void) {
    @autoreleasepool {
        NSString *name = metal_string("test");
        assert(metal_int(1).intValue == 1);
        NSException *base = [[NSException alloc] initWithName:name reason:name userInfo:nil];
        TestException *sub = [[TestException alloc] initWithName:name reason:name userInfo:nil];
        assert(route(base) == base && route(sub) == sub);
        /* Test the misleading type answer directly: CoreFoundation also
         * consults it while preprocessing a throw, before our handler. */
        assert(!metal_exception([Unrelated new]));
        id value = [NSObject new];
        @try {
            route(value);
            assert(0);
        } @catch (id other) {
            assert(other == value);
        }
    }
    return 0;
}
