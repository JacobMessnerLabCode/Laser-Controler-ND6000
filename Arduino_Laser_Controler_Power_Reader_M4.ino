/*
Written By Jacob Messner last edit: 04/20/2026
This code is also for the laser autocontroller, and it will not function properly without it. 
This is meant to be uploated to the M4 core, and it reads the analoug A0 pin, that is connected to the power meter. 
This alows for similtanous measurment of power and movment of crystal, not possible in any other way that I know of.
DO NOT CALL THE A0 PIN in the main code, ask the M4 core for its measurment. 
When uploading this program to the arduino, in the tools section change from main core to M4 core, or it will upload to the wrong one :). also remember to change back after
Make sure to partion the memory into 1.5mb M7, .5 M4
*/

#include "RPC.h"

int pin = A0; 
float currentMax = 0;
float currentVal = 0;

const int numReadings = 100; //number of stored readings
int readings[numReadings]; // Stores raw integer values for better precision
int writeIndex = 0;

// Function Prototypes
float averaged_reading(int n);
float median_reading(int n);
void reset_max();

void setup() {
  RPC.begin();
  
  // RPC.bind MUST be inside setup() to register the functions
  RPC.bind("averaged_reading", averaged_reading); 
  RPC.bind("median_reading", median_reading);
  RPC.bind("reset_max", reset_max);
  RPC.bind("get_max", get_max);

  // Initialize buffer
  for (int i = 0; i < numReadings; i++) readings[i] = 0;
}

void loop() {
  // 1. High-speed polling
  int raw = analogRead(A0); 
  
  // 2. Store in circular buffer
  readings[writeIndex] = raw;
  writeIndex = (writeIndex + 1) % numReadings; // Safe increment and wrap
  
  // 3. Update currentVal for instant checks (scaled)
  currentVal = (float)raw / 103.05; 

  // 4. Update currentMax based on a small average to filter noise
  float checkVal = averaged_reading(2);
  if (checkVal > currentMax) {
    currentMax = checkVal;
  }

  delayMicroseconds(10); // [cite: 119]
}

// Returns the average of the last 'n' readings
float averaged_reading(int n) {
  if (n > numReadings) n = numReadings;
  if (n <= 0) return 0;

  long sum = 0;
  for (int i = 0; i < n; i++) {
    // Look backwards from the current writeIndex
    int index = (writeIndex - 1 - i + numReadings) % numReadings;
    sum += readings[index];
  }
  
  return ((float)sum / n) / 103.05; // Apply scaling here [cite: 117]
}

// Returns the median of the last 'n' readings
float median_reading(int n) {
  if (n > numReadings) n = numReadings;
  if (n <= 0) return 0;

  int tempArray[numReadings];
  
  // 1. Collect last n readings
  for (int i = 0; i < n; i++) {
    int index = (writeIndex - 1 - i + numReadings) % numReadings;
    tempArray[i] = readings[index];
  }

  // 2. Simple Sort (Bubble Sort) [cite: 136]
  for (int i = 0; i < n - 1; i++) {
    for (int j = 0; j < n - i - 1; j++) {
      if (tempArray[j] > tempArray[j + 1]) {
        int temp = tempArray[j];
        tempArray[j] = tempArray[j + 1];
        tempArray[j + 1] = temp;
      }
    }
  }

  // 3. Return middle value [cite: 138]
  return ((float)tempArray[n / 2]) / 103.05;
}

void reset_max() {
  currentMax = 0;
}

float get_max() {
  return currentMax;
}