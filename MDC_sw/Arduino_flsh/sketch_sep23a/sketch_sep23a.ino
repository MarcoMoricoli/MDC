int sensorPin = A0;
int signalValue;
int threshold = 520; // da regolare in base al sensore
unsigned long lastBeat = 0;
int BPM;
int beatCount = 0;

void setup() {
  Serial.begin(9600);
}

void loop() {
  signalValue = analogRead(sensorPin);
  if (signalValue > threshold && (millis() - lastBeat) > 300) { 
    beatCount++;
    unsigned long currentTime = millis();
    BPM = 60000 / (currentTime - lastBeat);
    lastBeat = currentTime;
    Serial.print("BPM: ");
    Serial.println(BPM);
  }
  delay(10);
}
