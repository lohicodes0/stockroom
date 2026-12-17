#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PRODUCT_COUNT 10
#define OUTLET_COUNT 3
#define LOW_STOCK_LIMIT 10
#define DEAD_STOCK_DAYS 30.0
#define ACTIVITY_FILE "stock_activity.txt"
#define INVENTORY_FILE "inventory_data.txt"

struct Product {
    char name[20];
    int stock;
    float cost;
    float price;
};

/* Reads an integer in the requested range. Returns 0 when input ends. */
static int readInt(const char *prompt, int min, int max, int *value)
{
    char line[128];

    while (1) {
        char *end;
        long number;

        printf("%s", prompt);
        fflush(stdout);

        if (fgets(line, sizeof line, stdin) == NULL)
            return 0;

        if (strlen(line) == sizeof line - 1 &&
            line[sizeof line - 2] != '\n') {
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF)
                ;
            printf("Input is too long. Try again.\n");
            continue;
        }

        errno = 0;
        number = strtol(line, &end, 10);

        while (isspace((unsigned char)*end))
            end++;

        if (end == line || *end != '\0' || errno == ERANGE ||
            number < min || number > max) {
            printf("Enter a whole number from %d to %d.\n", min, max);
            continue;
        }

        *value = (int)number;
        return 1;
    }
}

/* Load the last-sale timestamps so dead-stock tracking survives restarts. */
static void loadLastSale(time_t lastSale[PRODUCT_COUNT], time_t now)
{
    FILE *file = fopen(ACTIVITY_FILE, "r");
    int i;

    for (i = 0; i < PRODUCT_COUNT; i++)
        lastSale[i] = now;

    if (file != NULL) {
        for (i = 0; i < PRODUCT_COUNT; i++) {
            long long timestamp;

            if (fscanf(file, "%lld", &timestamp) != 1 || timestamp < 0)
                break;
            lastSale[i] = (time_t)timestamp;
        }
        fclose(file);
    }
}

static void saveLastSale(const time_t lastSale[PRODUCT_COUNT])
{
    FILE *file = fopen(ACTIVITY_FILE, "w");
    int i;

    if (file == NULL) {
        printf("Could not save sale dates to %s.\n", ACTIVITY_FILE);
        return;
    }

    for (i = 0; i < PRODUCT_COUNT; i++)
        fprintf(file, "%lld\n", (long long)lastSale[i]);

    if (fclose(file) != 0)
        printf("Could not finish saving sale dates to %s.\n", ACTIVITY_FILE);
}

/* Load current godown and outlet quantities, if an inventory file exists. */
static int loadInventory(struct Product products[PRODUCT_COUNT],
                         int outletStock[OUTLET_COUNT][PRODUCT_COUNT])
{
    FILE *file = fopen(INVENTORY_FILE, "r");
    int godown[PRODUCT_COUNT];
    int outlets[OUTLET_COUNT][PRODUCT_COUNT];
    long long value;
    int i, j;

    if (file == NULL)
        return 0;

    for (i = 0; i < PRODUCT_COUNT; i++) {
        if (fscanf(file, "%lld", &value) != 1 || value < 0 || value > INT_MAX) {
            fclose(file);
            return 0;
        }
        godown[i] = (int)value;
    }

    for (i = 0; i < OUTLET_COUNT; i++) {
        for (j = 0; j < PRODUCT_COUNT; j++) {
            if (fscanf(file, "%lld", &value) != 1 ||
                value < 0 || value > INT_MAX) {
                fclose(file);
                return 0;
            }
            outlets[i][j] = (int)value;
        }
    }

    fclose(file);

    for (i = 0; i < PRODUCT_COUNT; i++)
        products[i].stock = godown[i];
    for (i = 0; i < OUTLET_COUNT; i++)
        for (j = 0; j < PRODUCT_COUNT; j++)
            outletStock[i][j] = outlets[i][j];

    return 1;
}

static void saveInventory(const struct Product products[PRODUCT_COUNT],
                          int outletStock[OUTLET_COUNT][PRODUCT_COUNT])
{
    FILE *file = fopen(INVENTORY_FILE, "w");
    int i, j;

    if (file == NULL) {
        printf("Could not save inventory to %s.\n", INVENTORY_FILE);
        return;
    }

    for (i = 0; i < PRODUCT_COUNT; i++)
        fprintf(file, "%d\n", products[i].stock);
    for (i = 0; i < OUTLET_COUNT; i++)
        for (j = 0; j < PRODUCT_COUNT; j++)
            fprintf(file, "%d\n", outletStock[i][j]);

    if (fclose(file) != 0)
        printf("Could not finish saving inventory to %s.\n", INVENTORY_FILE);
}

static long long unitsRequired(long long amount, double contributionPerUnit)
{
    double exactUnits = (double)amount / contributionPerUnit;
    long long wholeUnits = (long long)exactUnits;

    if ((double)wholeUnits < exactUnits)
        wholeUnits++;

    return wholeUnits;
}

static long long totalStock(int outletStock[OUTLET_COUNT][PRODUCT_COUNT],
                            const struct Product products[PRODUCT_COUNT],
                            int productIndex)
{
    long long total = products[productIndex].stock;
    int outletIndex;

    for (outletIndex = 0; outletIndex < OUTLET_COUNT; outletIndex++)
        total += outletStock[outletIndex][productIndex];

    return total;
}

int main(void)
{
    struct Product p[PRODUCT_COUNT] = {
        {"Rice", 100, 40, 50},
        {"Sugar", 80, 35, 45},
        {"Oil", 60, 100, 120},
        {"Dal", 70, 80, 95},
        {"Soap", 50, 30, 40},
        {"Tea", 40, 120, 150},
        {"Coffee", 30, 150, 180},
        {"Salt", 90, 15, 20},
        {"Wheat", 60, 35, 45},
        {"Biscuits", 75, 20, 25}
    };

    char outlet[OUTLET_COUNT][20] = {"Outlet1", "Outlet2", "Outlet3"};
    int outletStock[OUTLET_COUNT][PRODUCT_COUNT] = {0};
    time_t lastSale[PRODUCT_COUNT];
    time_t now = time(NULL);
    int choice, outletNumber, productNumber, quantity;
    int i, j;

    if (now == (time_t)-1)
        now = 0;

    loadLastSale(lastSale, now);
    saveLastSale(lastSale);
    if (!loadInventory(p, outletStock))
        saveInventory(p, outletStock);

    while (1) {
        printf("\n===== STOCK MANAGEMENT =====\n");
        printf("1. View Stock\n");
        printf("2. Supply to Outlet\n");
        printf("3. View Outlet Stock\n");
        printf("4. Restock\n");
        printf("5. Profit / Loss per Unit\n");
        printf("6. Exit\n");
        printf("7. Break-even Quantity\n");
        printf("8. Target Profit Quantity Planner\n");
        printf("9. Stock Health / Dead Stock\n");
        printf("10. Record Sale\n");

        if (!readInt("Enter choice: ", 1, 10, &choice))
            break;

        if (choice == 1) {
            printf("\n--- GODOWN STOCK ---\n");
            for (i = 0; i < PRODUCT_COUNT; i++)
                printf("%d. %s : %d\n", i + 1, p[i].name, p[i].stock);
        }
        else if (choice == 2) {
            printf("\n--- SUPPLY TO OUTLET ---\n");

            if (!readInt("Outlet (1-3): ", 1, OUTLET_COUNT, &outletNumber) ||
                !readInt("Product (1-10): ", 1, PRODUCT_COUNT, &productNumber))
                break;

            i = outletNumber - 1;
            j = productNumber - 1;

            if (p[j].stock == 0) {
                printf("This product is out of stock in the godown.\n");
                continue;
            }
            if (outletStock[i][j] == INT_MAX) {
                printf("This outlet cannot store any more of this product.\n");
                continue;
            }
            if (!readInt("Quantity: ", 1, INT_MAX, &quantity))
                break;

            if (quantity > p[j].stock) {
                printf("Not enough stock in the godown!\n");
            }
            else if (quantity > INT_MAX - outletStock[i][j]) {
                printf("That quantity exceeds the outlet's stock limit.\n");
            }
            else {
                p[j].stock -= quantity;
                outletStock[i][j] += quantity;
                saveInventory(p, outletStock);
                printf("Stock supplied successfully!\n");
            }
        }
        else if (choice == 3) {
            printf("\n--- OUTLET STOCK ---\n");

            for (i = 0; i < OUTLET_COUNT; i++) {
                int hasStock = 0;

                printf("\n%s:\n", outlet[i]);
                for (j = 0; j < PRODUCT_COUNT; j++) {
                    if (outletStock[i][j] > 0) {
                        printf("%s : %d\n", p[j].name, outletStock[i][j]);
                        hasStock = 1;
                    }
                }
                if (!hasStock)
                    printf("No stock\n");
            }
        }
        else if (choice == 4) {
            int maxQuantity;

            printf("\n--- RESTOCK ---\n");
            if (!readInt("Product (1-10): ", 1, PRODUCT_COUNT, &productNumber))
                break;

            i = productNumber - 1;
            maxQuantity = INT_MAX - p[i].stock;
            if (maxQuantity == 0) {
                printf("Godown stock has reached its limit for this product.\n");
                continue;
            }
            if (!readInt("Quantity: ", 1, maxQuantity, &quantity))
                break;

            p[i].stock += quantity;
            saveInventory(p, outletStock);
            printf("Stock restocked successfully!\n");
        }
        else if (choice == 5) {
            printf("\n--- PROFIT / LOSS PER UNIT ---\n");

            for (i = 0; i < PRODUCT_COUNT; i++) {
                if (p[i].price > p[i].cost)
                    printf("%s : Profit = %.2f\n", p[i].name,
                           p[i].price - p[i].cost);
                else if (p[i].price < p[i].cost)
                    printf("%s : Loss = %.2f\n", p[i].name,
                           p[i].cost - p[i].price);
                else
                    printf("%s : Break-even\n", p[i].name);
            }
        }
        else if (choice == 6) {
            break;
        }
        else if (choice == 7) {
            int fixedCost;
            double contribution;
            long long breakEvenQuantity;

            printf("\n--- BREAK-EVEN QUANTITY ---\n");
            if (!readInt("Product (1-10): ", 1, PRODUCT_COUNT, &productNumber) ||
                !readInt("Fixed costs (whole currency amount): ",
                         0, INT_MAX, &fixedCost))
                break;

            i = productNumber - 1;
            contribution = (double)p[i].price - p[i].cost;

            if (fixedCost == 0) {
                printf("Break-even quantity for %s: 0 units\n", p[i].name);
            }
            else if (contribution <= 0.0) {
                printf("%s has no positive contribution per unit; "
                       "break-even cannot be reached.\n", p[i].name);
            }
            else {
                breakEvenQuantity = unitsRequired(fixedCost, contribution);
                printf("Break-even quantity for %s: %lld units\n",
                       p[i].name, breakEvenQuantity);
            }
        }
        else if (choice == 8) {
            int fixedCost, targetProfit;
            long long totalAmount;
            long long requiredQuantity;
            double contribution;

            printf("\n--- TARGET PROFIT QUANTITY PLANNER ---\n");
            if (!readInt("Product (1-10): ", 1, PRODUCT_COUNT, &productNumber) ||
                !readInt("Fixed costs (whole currency amount): ",
                         0, INT_MAX, &fixedCost) ||
                !readInt("Target profit (whole currency amount): ",
                         0, INT_MAX, &targetProfit))
                break;

            i = productNumber - 1;
            totalAmount = (long long)fixedCost + targetProfit;
            contribution = (double)p[i].price - p[i].cost;

            if (totalAmount == 0) {
                printf("Required quantity for %s: 0 units\n", p[i].name);
            }
            else if (contribution <= 0.0) {
                printf("%s has no positive contribution per unit; "
                       "the target cannot be reached.\n", p[i].name);
            }
            else {
                requiredQuantity = unitsRequired(totalAmount, contribution);
                printf("To cover fixed costs and earn %d, sell at least "
                       "%lld units of %s.\n",
                       targetProfit, requiredQuantity, p[i].name);
            }
        }
        else if (choice == 9) {
            double daysInactive;

            printf("\n--- STOCK HEALTH / DEAD STOCK ---\n");
            printf("Low stock: %d units or fewer; dead stock: no sale "
                   "for %.0f days.\n", LOW_STOCK_LIMIT, DEAD_STOCK_DAYS);

            now = time(NULL);
            if (now == (time_t)-1)
                now = 0;

            printf("%-3s %-12s %-12s %-14s %s\n",
                   "No.", "Product", "Total stock", "Days inactive", "Status");

            for (i = 0; i < PRODUCT_COUNT; i++) {
                long long currentStock = totalStock(outletStock, p, i);
                daysInactive = difftime(now, lastSale[i]) / 86400.0;

                if (currentStock == 0) {
                    printf("%-3d %-12s %-12lld %-14.0f %s\n",
                           i + 1, p[i].name, currentStock, daysInactive,
                           "OUT OF STOCK");
                }
                else if (daysInactive >= DEAD_STOCK_DAYS) {
                    printf("%-3d %-12s %-12lld %-14.0f %s\n",
                           i + 1, p[i].name, currentStock, daysInactive,
                           "DEAD STOCK");
                }
                else if (currentStock <= LOW_STOCK_LIMIT) {
                    printf("%-3d %-12s %-12lld %-14.0f %s\n",
                           i + 1, p[i].name, currentStock, daysInactive,
                           "LOW STOCK");
                }
                else {
                    printf("%-3d %-12s %-12lld %-14.0f %s\n",
                           i + 1, p[i].name, currentStock, daysInactive,
                           "HEALTHY");
                }
            }
        }
        else if (choice == 10) {
            printf("\n--- RECORD SALE ---\n");
            if (!readInt("Outlet (1-3): ", 1, OUTLET_COUNT, &outletNumber) ||
                !readInt("Product (1-10): ", 1, PRODUCT_COUNT, &productNumber))
                break;

            i = outletNumber - 1;
            j = productNumber - 1;

            if (outletStock[i][j] == 0) {
                printf("That outlet has no stock of %s.\n", p[j].name);
                continue;
            }
            if (!readInt("Quantity sold: ", 1, outletStock[i][j], &quantity))
                break;

            outletStock[i][j] -= quantity;
            saveInventory(p, outletStock);
            now = time(NULL);
            if (now != (time_t)-1)
                lastSale[j] = now;
            saveLastSale(lastSale);

            printf("Sale recorded: %d unit(s) of %s from %s.\n",
                   quantity, p[j].name, outlet[i]);
            printf("Revenue: %.2f; profit/loss: %.2f\n",
                   quantity * (double)p[j].price,
                   quantity * ((double)p[j].price - p[j].cost));
        }
    }

    saveLastSale(lastSale);
    saveInventory(p, outletStock);
    return 0;
}
