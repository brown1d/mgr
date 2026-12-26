#include <stdlib.h>

double getload(void) {
    double load;
    return getloadavg(&load, 1) == 1 ? load : 0.0;
}
