#include "body.h"

namespace ns {

VisionFeed& visionFeed() {
    static VisionFeed feed;
    return feed;
}

}  // namespace ns
