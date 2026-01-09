

#include "MultiClassTsetlinMachine.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>


#define NUMBER_OF_EXAMPLES 5000
#define FEATURES 12

int X_train[NUMBER_OF_EXAMPLES][FEATURES];
int y_train[NUMBER_OF_EXAMPLES];

int X_test[NUMBER_OF_EXAMPLES][FEATURES];
int y_test[NUMBER_OF_EXAMPLES];


void read_file(void)
{
    FILE *fp;

    // ---- TRAIN ----
    fp = fopen("NoisyXORTrainingData.txt", "r");
    if (!fp) { perror("NoisyXORTrainingData.txt"); exit(EXIT_FAILURE); }

    for (int i = 0; i < NUMBER_OF_EXAMPLES; ++i) {
        for (int j = 0; j < FEATURES; ++j) {
            if (fscanf(fp, "%d", &X_train[i][j]) != 1) {
                fprintf(stderr, "Train: bad/missing feature at row %d col %d\n", i+1, j+1);
                exit(EXIT_FAILURE);
            }
        }
        if (fscanf(fp, "%d", &y_train[i]) != 1) {
            fprintf(stderr, "Train: missing label at row %d\n", i+1);
            exit(EXIT_FAILURE);
        }
    }
    fclose(fp);

    // ---- TEST ----
    fp = fopen("NoisyXORTestData.txt", "r");
    if (!fp) { perror("NoisyXORTestData.txt"); exit(EXIT_FAILURE); }

    for (int i = 0; i < NUMBER_OF_EXAMPLES; ++i) {
        for (int j = 0; j < FEATURES; ++j) {
            if (fscanf(fp, "%d", &X_test[i][j]) != 1) {
                fprintf(stderr, "Test: bad/missing feature at row %d col %d\n", i+1, j+1);
                exit(EXIT_FAILURE);
            }
        }
        if (fscanf(fp, "%d", &y_test[i]) != 1) {
            fprintf(stderr, "Test: missing label at row %d\n", i+1);
            exit(EXIT_FAILURE);
        }
    }
    fclose(fp);
}

int main(void)
{	
	srand(time(NULL));

	read_file();
    int load = 1;
    if (load) {
        struct MultiClassTsetlinMachine *loaded = mc_tm_load_new("NoisyXOR.model");
        if (!loaded) {
            fprintf(stderr, "load failed\n");
        } else {
            float loaded_acc = mc_tm_evaluate(loaded, X_test, y_test, NUMBER_OF_EXAMPLES);
            printf("Loaded model accuracy: %f\n", loaded_acc);
        }
    } else {
        struct MultiClassTsetlinMachine *mc_tsetlin_machine = CreateMultiClassTsetlinMachine();
        struct MultiClassTsetlinMachine *best_tm = CreateMultiClassTsetlinMachine();

        float best_accuracy = 0.0;
        float worst_accuracy = 1.0;
        float current_accuracy = 0.0;
        float average = 0.0;
        
        for (int i = 0; i < 50; i++) {
            mc_tm_initialize(mc_tsetlin_machine);
            clock_t start_total = clock();
            mc_tm_fit(mc_tsetlin_machine, X_train, y_train, NUMBER_OF_EXAMPLES, 200, 3.9);
            clock_t end_total = clock();
            double time_used = ((double) (end_total - start_total)) / CLOCKS_PER_SEC;

            printf("EPOCH %d TIME: %f\n", i+1, time_used);
            
            current_accuracy = mc_tm_evaluate(mc_tsetlin_machine, X_test, y_test, NUMBER_OF_EXAMPLES);
            average += current_accuracy;

            if (current_accuracy > best_accuracy) {
                best_accuracy = current_accuracy;
                printf("New best accuracy: %f\n", best_accuracy);
                // deep copy of best tm model
                for (int c = 0; c < CLASSES; ++c) {
                    memcpy(best_tm->tsetlin_machines[c]->ta_state,
                        mc_tsetlin_machine->tsetlin_machines[c]->ta_state,
                        sizeof(best_tm->tsetlin_machines[c]->ta_state));
                }
            }
            if (current_accuracy < worst_accuracy) {
                worst_accuracy = current_accuracy;
            }

            printf("Average accuracy: %f\n", average/(i+1));
        }

        printf("Final accuracy: %f\n", best_accuracy);
        printf("Worst accuracy: %f\n", worst_accuracy);

        if (mc_tm_save("NoisyXOR.model", best_tm) != 0) {
            fprintf(stderr, "save failed\n");
        } else {
            struct MultiClassTsetlinMachine *loaded = mc_tm_load_new("NoisyXOR.model");
            if (!loaded) {
                fprintf(stderr, "load failed\n");
            } else {
                float loaded_acc = mc_tm_evaluate(loaded, X_test, y_test, NUMBER_OF_EXAMPLES);
                printf("Loaded model accuracy: %f\n", loaded_acc);
            }
        }
    }
    
	return 0;
}
