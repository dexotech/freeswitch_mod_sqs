/*
 * sqs_helper.cpp - stitches the FS module to AWS SQS and SNS SDKs
 *
 * Copyright © 2026 Dextrous Technologies, LLC
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include "sqs_helper.h"

#include <aws/core/Aws.h>
#include <aws/sqs/SQSClient.h>
#include <aws/sqs/model/SendMessageRequest.h>
#include <aws/sqs/model/SendMessageResult.h>
#include <aws/sns/SNSClient.h>
#include <aws/sns/model/PublishRequest.h>
#include <aws/sns/model/PublishResult.h>
#include <aws/sns/model/MessageAttributeValue.h>
#include <aws/core/auth/AWSCredentialsProvider.h>
#include <aws/core/auth/AWSCredentialsProviderChain.h>
#include <cstring>
#include <memory>
#include <mutex>

// Thread-safe initialization and shutdown
static std::once_flag sdk_init_flag;
static std::once_flag sdk_shutdown_flag;

// access_key_id/secret_key are optional: when either is NULL or empty,
// the AWS SDK default credential provider chain is used instead
// (environment variables, shared credential file, IAM instance profile).
static std::shared_ptr<Aws::Auth::AWSCredentialsProvider> make_credentials_provider(const aws_config_t* config) {
	if (config->access_key_id != nullptr && config->secret_key != nullptr
		&& config->access_key_id[0] != '\0' && config->secret_key[0] != '\0') {
		Aws::Auth::AWSCredentials credentials;
		credentials.SetAWSAccessKeyId(Aws::String(config->access_key_id));
		credentials.SetAWSSecretKey(Aws::String(config->secret_key));
		return std::make_shared<Aws::Auth::SimpleAWSCredentialsProvider>(credentials);
	}

	return std::make_shared<Aws::Auth::DefaultAWSCredentialsProviderChain>();
}

// Parse region from an SNS topic ARN: arn:aws:sns:REGION:account:topic
// Returns empty string if the ARN cannot be parsed.
static Aws::String region_from_topic_arn(const char* topic_arn) {
	if (topic_arn == nullptr || topic_arn[0] == '\0') {
		return Aws::String();
	}

	const char* prefix = "arn:aws:sns:";
	const size_t prefix_len = strlen(prefix);
	if (strncmp(topic_arn, prefix, prefix_len) != 0) {
		return Aws::String();
	}

	const char* region_start = topic_arn + prefix_len;
	const char* region_end = strchr(region_start, ':');
	if (region_end == nullptr || region_end == region_start) {
		return Aws::String();
	}

	return Aws::String(region_start, static_cast<size_t>(region_end - region_start));
}

static void add_string_attribute(Aws::SNS::Model::PublishRequest& request, const char* name, const char* value) {
	if (name == nullptr || value == nullptr || value[0] == '\0') {
		return;
	}

	Aws::SNS::Model::MessageAttributeValue attr;
	attr.SetDataType("String");
	attr.SetStringValue(value);
	request.AddMessageAttributes(name, attr);
}

// Initialize the AWS SDK (thread-safe)
extern "C" void initialize_aws_sdk() {
	std::call_once(sdk_init_flag, []() {
		Aws::SDKOptions options;
		Aws::InitAPI(options);
	});
}

// Shutdown the AWS SDK (thread-safe)
extern "C" void shutdown_aws_sdk() {
	std::call_once(sdk_shutdown_flag, []() {
		Aws::SDKOptions options;
		Aws::ShutdownAPI(options);
	});
}

// Send a message to SQS (thread-safe)
extern "C" int send_message_to_sqs(const aws_config_t* config, const sqs_message_t* msg, char** error_message) {
	if (config == nullptr || msg == nullptr || config->queue_url == nullptr) {
		if (error_message) {
			*error_message = strdup("invalid SQS send arguments");
		}
		return -1;
	}

	Aws::Client::ClientConfiguration clientConfig;
	auto provider = make_credentials_provider(config);
	Aws::SQS::SQSClient sqs(provider, clientConfig);

	Aws::SQS::Model::SendMessageRequest request;
	request.SetQueueUrl(config->queue_url);
	request.SetMessageBody(msg->body != nullptr ? msg->body : "");

	if (msg->message_group_id != nullptr) {
		request.SetMessageGroupId(msg->message_group_id);
	}

	if (msg->message_deduplication_id != nullptr) {
		request.SetMessageDeduplicationId(msg->message_deduplication_id);
	}

	auto outcome = sqs.SendMessage(request);

	if (!outcome.IsSuccess()) {
		if (error_message) {
			*error_message = strdup(outcome.GetError().GetMessage().c_str());
		}
		return -1;
	}

	return 0;
}

// Publish a message to SNS (thread-safe)
extern "C" int publish_message_to_sns(const aws_config_t* config, const sqs_message_t* msg, char** error_message) {
	if (config == nullptr || msg == nullptr || config->topic_arn == nullptr) {
		if (error_message) {
			*error_message = strdup("invalid SNS publish arguments");
		}
		return -1;
	}

	Aws::Client::ClientConfiguration clientConfig;
	Aws::String region = region_from_topic_arn(config->topic_arn);
	if (!region.empty()) {
		clientConfig.region = region;
	}

	auto provider = make_credentials_provider(config);
	Aws::SNS::SNSClient sns(provider, clientConfig);

	Aws::SNS::Model::PublishRequest request;
	request.SetTopicArn(config->topic_arn);
	request.SetMessage(msg->body != nullptr ? msg->body : "");

	if (msg->subject != nullptr && msg->subject[0] != '\0') {
		request.SetSubject(msg->subject);
	}

	add_string_attribute(request, "switch_name", msg->switch_name);
	add_string_attribute(request, "event_name", msg->event_name);

	if (msg->message_group_id != nullptr) {
		request.SetMessageGroupId(msg->message_group_id);
	}

	if (msg->message_deduplication_id != nullptr) {
		request.SetMessageDeduplicationId(msg->message_deduplication_id);
	}

	auto outcome = sns.Publish(request);

	if (!outcome.IsSuccess()) {
		if (error_message) {
			*error_message = strdup(outcome.GetError().GetMessage().c_str());
		}
		return -1;
	}

	return 0;
}
